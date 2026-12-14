set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE dynamic)
# Let cppwinrt actually find the Windows SDK
set(VCPKG_ENV_PASSTHROUGH PATH;WindowsSDKDir;WindowsSDKVersion)

set(VCPKG_CMAKE_SYSTEM_NAME MinGW)

set(VCPKG_BUILD_TYPE release)
