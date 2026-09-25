#pragma once

#include <qset.h>
#include <QDialog>
#include <QItemSelection>

#include "modplatform/ResourceType.h"
#include "ui/instanceview/InstanceProxyModel.h"

namespace Ui {
class ImportResourceDialog;
}

class ImportResourceDialog : public QDialog {
    Q_OBJECT

   public:
    explicit ImportResourceDialog(QString filePath, ModPlatform::ResourceType type, QWidget* parent = nullptr);
    ~ImportResourceDialog() override;
    QString selectedInstanceKey;

    void filterBy(QStringList mcVersions, QSet<ModLoaderType> loader = {});

   private:
    Ui::ImportResourceDialog* m_ui;
    ModPlatform::ResourceType m_resourceType;
    QString m_filePath;
    InstanceProxyModel* m_proxyModel;

    QStringList m_mcVersions;
    QSet<ModLoaderType> m_loader;

    void setSelectedInstanceKey(QString key);
    void selectFirstInstance();

   private slots:
    void selectionChanged(QItemSelection, QItemSelection);
    void activated(QModelIndex);
    void showAllInstances(bool checked);
};
