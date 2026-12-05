#pragma once

#include <QMainWindow>
#include <QSortFilterProxyModel>

#include "Application.h"
#include "minecraft/MinecraftInstance.h"
#include "ui/pages/BasePage.h"

class ResourceFolderModel;

namespace Ui {
class ExternalResourcesPage;
}

/* This page is used as a base for pages in which the user can manage external resources
 * related to the game, such as mods, shaders or resource packs. */
class ExternalResourcesPage : public QMainWindow, public BasePage {
    Q_OBJECT

   public:
    explicit ExternalResourcesPage(MinecraftInstance* instance, ResourceFolderModel* model, QWidget* parent = nullptr);
    ~ExternalResourcesPage() override;

    QString displayName() const override = 0;
    QIcon icon() const override = 0;
    QString id() const override = 0;
    QString helpPage() const override = 0;

    bool apply() override;

    bool shouldDisplay() const override = 0;
    QString extraHeaderInfoString();

    void openedImpl() override;
    void closedImpl() override;

    void retranslate() override;

   protected:
    bool event(QEvent* ev) override;
    bool eventFilter(QObject* obj, QEvent* ev) override;
    bool listFilter(QKeyEvent* keyEvent);
    QMenu* createPopupMenu() override;

   public slots:
    virtual void updateActions();
    virtual void updateFrame(const QModelIndex& current, const QModelIndex& previous);

   protected slots:
    void itemActivated(const QModelIndex& index);
    void filterTextChanged(const QString& newContents);

    virtual void addItem();
    void removeItem();
    virtual void removeItems(const QItemSelection& selection);

    virtual void enableItem();
    virtual void disableItem();

    virtual void viewHomepage();

    virtual void viewFolder();
    virtual void viewConfigs();

    void showContextMenu(const QPoint& pos);
    void showHeaderContextMenu(const QPoint& pos);

    void lockUpdates();
    void unlockUpdates();

   private:
    void resizeEnabledColumn();

   protected:
    MinecraftInstance* m_instance = nullptr;

    Ui::ExternalResourcesPage* m_ui = nullptr;
    ResourceFolderModel* m_model;
    QSortFilterProxyModel* m_filterModel = nullptr;

    QString m_fileSelectionFilter;
    QString m_viewFilter;
};
