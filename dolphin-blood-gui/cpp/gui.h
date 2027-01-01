#pragma once
#include <QMainWindow>
#include <QLineEdit>
#include <QTreeView>
#include <QListView>
#include <QListWidget>
#include <QFileSystemModel>
#include <QSplitter>
#include <QToolBar>
#include <QStatusBar>
#include <QLabel>
#include <QSortFilterProxyModel>
#include <QUrl>
#include <QMenu>
#include <QToolButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QStackedWidget>
#include <QFrame>
#include <QPushButton>
#include <QScrollArea>
#include <QButtonGroup>
#include <QSlider>
#include <QTextBrowser>
#include <QSettings>
#include <QActionGroup>
#include <QCloseEvent>
#include <QMouseEvent>
#include <QEvent>
#include <QStorageInfo>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QLocale>
#include <QSet>
#include <QFileSystemWatcher>
#include <QTimer>

class DolphinFilterProxy : public QSortFilterProxyModel {
public:
    explicit DolphinFilterProxy(QObject *parent=nullptr): QSortFilterProxyModel(parent) {
        setSortCaseSensitivity(Qt::CaseInsensitive);
        setDynamicSortFilter(true);
    }
    void setNameFilterText(const QString &t) {
        if (m_text == t) return;
        beginFilterChange();
        m_text = t;
        endFilterChange(QSortFilterProxyModel::Direction::Rows);
    }
    void setShowHidden(bool on) {
        if (m_showHidden == on) return;
        beginFilterChange();
        m_showHidden = on;
        endFilterChange(QSortFilterProxyModel::Direction::Rows);
    }
    void setDirsFirst(bool on) {
        if (m_dirsFirst == on) return;
        beginFilterChange();
        m_dirsFirst = on;
        endFilterChange(QSortFilterProxyModel::Direction::Rows);
    }
protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override {
        QFileSystemModel *m = qobject_cast<QFileSystemModel*>(sourceModel());
        if (!m) return true;
        QModelIndex idx = m->index(sourceRow, 0, sourceParent);
        const QString name = m->fileName(idx);
        if (name.isEmpty()) return true;
        if (!m_showHidden && name.startsWith('.')) return false;
        if (!m_text.isEmpty() && !name.contains(m_text, Qt::CaseInsensitive)) return false;
        return true;
    }
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override {
        QFileSystemModel *m = qobject_cast<QFileSystemModel*>(sourceModel());
        if (!m) return QSortFilterProxyModel::lessThan(left, right);
        if (m_dirsFirst) {
            const QModelIndex l0 = left.sibling(left.row(), 0);
            const QModelIndex r0 = right.sibling(right.row(), 0);
            const bool ld = m->isDir(l0);
            const bool rd = m->isDir(r0);
            if (ld != rd) return ld; // folders first
        }
        if (left.column() == 0) {
            const QString ln = m->fileName(left).toLower();
            const QString rn = m->fileName(right).toLower();
            if (ln == rn) return QSortFilterProxyModel::lessThan(left, right);
            return ln < rn;
        }
        return QSortFilterProxyModel::lessThan(left, right);
    }
private:
    QString m_text;
    bool m_showHidden = false;
    bool m_dirsFirst = true;
};

struct FilePane {
    QWidget *container = nullptr;
    QTreeView *details = nullptr;
    QListView *icons = nullptr;
    QStandardItemModel *viewModel = nullptr;
    QString path;
    QStringList backHistory;
    QStringList forwardHistory;
};

class DolphinWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit DolphinWindow(const QString &startPath, QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private slots:
    void goBack();
    void goForward();
    void goUp();
    void goHome();
    void activateIndex(const QModelIndex &index);
    void selectionChanged();
    void toggleHidden(bool on);
    void setIconsView();
    void setDetailsView();
    void setCompactView();
    void showContextMenu(const QPoint &pos);
    void doNewFolder();
    void doRename();
    void doDeleteToTrash();
    void doDeletePermanent();
    void doCopy();
    void doCut();
    void doPaste();
    void doOpenTerminal();
    void doOpenFile();
    void doRefresh();
    void applyFilter(const QString &text);
    void pathEdited();
    void toggleSplit();
    void togglePathEditor();
    void onPlaceActivated(QListWidgetItem *item);
    void toggleDarkMode(bool on);
    void toggleMenuBar(bool on);
    void togglePlacesPanel(bool on);
    void toggleInfoPanel(bool on);
    void showInfoForSelection();
    void updateZoom(int value);
    void setSortByName();
    void setSortBySize();
    void setSortByType();
    void setSortByDate();
    void toggleSortDescending(bool on);
    void toggleSortDirsFirst(bool on);
    void toggleGroupByDate(bool on);

private:
    void navigateTo(const QString &path, bool pushHistory);
    QString selectedPath() const;
    QModelIndex mapToSource(const QModelIndex &proxyIndex) const; // compat
    void updateStatus();
    void syncNavActions();
    void setupUi(const QString &startPath);
    void setupPlaces();
    void setupMenus();
    void rebuildBreadcrumb();
    void addPlaceSection(const QString &title);
    void addPlace(const QString &name, const QString &path, const QString &iconName);
    FilePane& activePane();
    const FilePane& activePane() const;
    QAbstractItemView* activeView();
    void setActivePane(int idx);
    void updateViewModeActions();
    void applyTheme(bool dark);
    void restoreSettings();
    void saveSettings();
    void applyZoom(int value);
    void updateSortIndicator();
    void rebuildPaneModel(FilePane &pane);
    void rebuildAllModels();
    QString itemPathFromIndex(const QModelIndex &index) const;
    bool isGroupIndex(const QModelIndex &index) const;
    void scheduleRefresh();
    void refreshCurrentViews();
    void setupPaneCommon(FilePane &pane);

    QFileSystemModel *m_model = nullptr;
    DolphinFilterProxy *m_proxy = nullptr; // legacy (not used for grouped view)

    FilePane m_pane1;
    FilePane m_pane2;
    int m_activePane = 0;
    bool m_split = false;

    QSplitter *m_splitter = nullptr;
    QSplitter *m_viewsSplitter = nullptr;
    QLineEdit *m_pathEdit = nullptr;
    QLineEdit *m_filterEdit = nullptr;
    QToolBar *m_toolBar = nullptr;
    QLabel *m_statusLeft = nullptr;
    QLabel *m_statusRight = nullptr;
    QListWidget *m_placesList = nullptr;
    QWidget *m_placesPanel = nullptr;
    QWidget *m_breadcrumbWidget = nullptr;
    QHBoxLayout *m_breadcrumbLayout = nullptr;
    QStackedWidget *m_locationStack = nullptr;
    QAction *m_backAct = nullptr;
    QAction *m_forwardAct = nullptr;
    QAction *m_upAct = nullptr;
    QAction *m_iconsAct = nullptr;
    QAction *m_detailsAct = nullptr;
    QAction *m_compactAct = nullptr;
    QAction *m_splitAct = nullptr;
    QAction *m_editPathAct = nullptr;
    QAction *m_darkModeAct = nullptr;
    QAction *m_showMenuBarAct = nullptr;
    QAction *m_showPlacesAct = nullptr;
    QAction *m_showInfoAct = nullptr;
    QAction *m_sortNameAct = nullptr;
    QAction *m_sortSizeAct = nullptr;
    QAction *m_sortTypeAct = nullptr;
    QAction *m_sortDateAct = nullptr;
    QAction *m_sortDescAct = nullptr;
    QAction *m_sortDirsFirstAct = nullptr;
    QAction *m_groupByDateAct = nullptr;
    QSlider *m_zoomSlider = nullptr;
    QWidget *m_infoPanel = nullptr;
    QTextBrowser *m_infoView = nullptr;
    QFileSystemWatcher *m_watcher = nullptr;
    QTimer *m_refreshTimer = nullptr;

    QString m_currentPath;
    QStringList m_clipboard;
    bool m_clipboardCut = false;
    enum class ViewMode { Icons, Compact, Details };
    ViewMode m_viewMode = ViewMode::Icons;
    bool m_darkMode = false;
    int m_zoom = 96;
    bool m_dirsFirst = true;
    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;
    int m_sortColumn = 0;
    bool m_groupByDate = true;
    bool m_showHidden = false;
    QString m_nameFilter;
};

extern "C" int db_gui_run(int argc, char** argv, const char* start_path);
