// SPDX-License-Identifier: GPL-3.0-only
#include "Sandbox.h"

#ifdef Q_OS_WIN

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QUuid>

#include <windows.h>

#include <aclapi.h>
#include <sddl.h>
#include <userenv.h>
#include <algorithm>
#include <vector>

namespace Sandbox {

struct WinSandbox::Impl {
    PSID appContainerSid = nullptr;
    std::wstring profileName;
    PSID internetClientSid = nullptr;
    std::vector<std::wstring> grantedPaths;
    SECURITY_CAPABILITIES caps{};
    SID_AND_ATTRIBUTES capability{};  // referenced by caps, so it lives here
    // must outlive CreateProcess; Qt's STARTUPINFO is too small to carry an attribute list
    STARTUPINFOEXW startupInfo{};
    std::vector<char> attributeListBuffer;
    bool attributeListReady = false;

    ~Impl()
    {
        if (attributeListReady)
            DeleteProcThreadAttributeList(reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeListBuffer.data()));
        if (internetClientSid)
            LocalFree(internetClientSid);
        if (appContainerSid)
            FreeSid(appContainerSid);
    }
};

namespace {

// Adds (or with REVOKE_ACCESS removes) an ACE for the container on `path`. Inherited by children.
bool setAccess(PSID sid, const std::wstring& path, DWORD access, ACCESS_MODE mode, QString* error)
{
    PACL oldDacl = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    DWORD rc = GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &oldDacl, nullptr, &sd);
    if (rc == ERROR_SUCCESS && !oldDacl) {  // NULL DACL = everyone has access; adding one ACE would lock everybody else out
        LocalFree(sd);
        if (error)
            *error = QString("%1 has no ACL (non-NTFS volume?)").arg(QString::fromStdWString(path));
        return false;
    }
    if (rc != ERROR_SUCCESS) {
        if (error)
            *error = QString("GetNamedSecurityInfo failed for %1 (%2)").arg(QString::fromStdWString(path)).arg(rc);
        return false;
    }
    EXPLICIT_ACCESSW ea{};
    ea.grfAccessPermissions = access;
    ea.grfAccessMode = mode;
    ea.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
    ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    ea.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    ea.Trustee.ptstrName = reinterpret_cast<LPWSTR>(sid);

    PACL newDacl = nullptr;
    rc = SetEntriesInAclW(1, &ea, oldDacl, &newDacl);
    if (rc == ERROR_SUCCESS) {
        rc = SetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, newDacl,
                                   nullptr);
        LocalFree(newDacl);
    }
    LocalFree(sd);
    if (rc != ERROR_SUCCESS && error)
        *error = QString("Could not change permissions on %1 (%2)").arg(QString::fromStdWString(path)).arg(rc);
    return rc == ERROR_SUCCESS;
}

}  // namespace

WinSandbox::~WinSandbox()
{
    if (!d)
        return;
    for (const auto& path : d->grantedPaths)
        setAccess(d->appContainerSid, path, 0, REVOKE_ACCESS, nullptr);
    if (!d->profileName.empty())
        DeleteAppContainerProfile(d->profileName.c_str());
}

std::unique_ptr<WinSandbox> WinSandbox::create(const QString& instanceId, const Policy& policy, QString* error)
{
    std::unique_ptr<WinSandbox> sb(new WinSandbox);
    sb->d = std::make_unique<Impl>();
    auto& d = *sb->d;

    // stable per-instance name (max 64 chars)
    // per-launch name: two launches of one instance must not share a SID (the first to exit would revoke the other's grants)
    const auto hash =
        QCryptographicHash::hash((instanceId + QUuid::createUuid().toString()).toUtf8(), QCryptographicHash::Sha1).toHex().left(32);
    const std::wstring name = (QStringLiteral("PrismSandbox.") + QString::fromLatin1(hash)).toStdWString();
    sb->d->profileName = name;

    HRESULT hr = CreateAppContainerProfile(name.c_str(), L"Prism Launcher sandbox", L"Prism Launcher instance sandbox", nullptr, 0,
                                           &d.appContainerSid);
    if (hr == HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS))
        hr = DeriveAppContainerSidFromAppContainerName(name.c_str(), &d.appContainerSid);
    if (FAILED(hr)) {
        if (error)
            *error = QString("Could not create the sandbox profile (0x%1)").arg(static_cast<quint32>(hr), 0, 16);
        return nullptr;
    }

    d.caps.AppContainerSid = d.appContainerSid;
    if (!policy.blockNetwork) {
        DWORD size = SECURITY_MAX_SID_SIZE;
        d.internetClientSid = LocalAlloc(LPTR, size);
        if (!d.internetClientSid || !CreateWellKnownSid(WinCapabilityInternetClientSid, nullptr, d.internetClientSid, &size)) {
            if (error)
                *error = "Could not create the network capability";
            return nullptr;
        }
        d.capability.Sid = d.internetClientSid;
        d.capability.Attributes = SE_GROUP_ENABLED;
        d.caps.Capabilities = &d.capability;
        d.caps.CapabilityCount = 1;
    }

    // Build the attribute list now so every failure surfaces before the game starts (fail closed).
    SIZE_T listSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &listSize);
    d.attributeListBuffer.assign(listSize, 0);
    auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(d.attributeListBuffer.data());
    if (!InitializeProcThreadAttributeList(list, 1, 0, &listSize)) {
        if (error)
            *error = "Could not prepare the sandbox process attributes";
        return nullptr;
    }
    d.attributeListReady = true;
    if (!UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES, &d.caps, sizeof(d.caps), nullptr, nullptr)) {
        if (error)
            *error = "Could not attach the sandbox to the process";
        return nullptr;
    }
    d.startupInfo.lpAttributeList = list;

    // ro first, rw second: an overlapping writable path must win
    const DWORD roAccess = GENERIC_READ | GENERIC_EXECUTE;
    const DWORD rwAccess = GENERIC_ALL;
    QStringList granted;
    for (int pass = 0; pass < 2; ++pass) {
        for (const auto& path : pass == 0 ? policy.ro : policy.rw) {
            QFileInfo fi(path);
            if (!fi.exists())
                continue;
            const QString canonical = fi.canonicalFilePath();
            // inherited ACEs already cover anything below a path granted before (and avoid re-walking big trees)
            const bool covered = std::any_of(granted.begin(), granted.end(),
                                             [&](const QString& g) { return canonical.startsWith(g + "/", Qt::CaseInsensitive); });
            if (covered && pass == 0)
                continue;
            const auto native = QDir::toNativeSeparators(canonical).toStdWString();
            // record before granting so a half-applied set is still revoked
            d.grantedPaths.push_back(native);
            granted << canonical;
            if (!setAccess(d.appContainerSid, native, pass == 0 ? roAccess : rwAccess, GRANT_ACCESS, error)) {
                // e.g. Program Files: a non-admin can't edit that ACL, but it is already readable by app containers
                if (pass == 0)
                    continue;
                return nullptr;  // writable grants are required; destructor revokes what was granted
            }
        }
    }
    return sb;
}

void WinSandbox::attach(QProcess& process)
{
    process.setCreateProcessArgumentsModifier([this](QProcess::CreateProcessArguments* args) {
        auto& d = *this->d;
        // copy Qt's startup info (pipe handles, flags) into an extended one that can carry the AppContainer attribute
        STARTUPINFOW* qt = args->startupInfo;
        auto* list = d.startupInfo.lpAttributeList;
        d.startupInfo = {};
        d.startupInfo.lpAttributeList = list;
        d.startupInfo.StartupInfo = *qt;
        d.startupInfo.StartupInfo.cb = sizeof(STARTUPINFOEXW);

        args->startupInfo = reinterpret_cast<STARTUPINFOW*>(&d.startupInfo);
        args->flags |= EXTENDED_STARTUPINFO_PRESENT;
        // CreateProcess inherits Qt's pipe handles only when inheritHandles is true; Qt already sets this.
    });
}

}  // namespace Sandbox

#endif
