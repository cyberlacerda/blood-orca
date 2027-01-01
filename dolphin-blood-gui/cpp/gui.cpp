#include "gui.h"
#include <QApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QWidget>
#include <QDir>
#include <QFileInfo>
#include <QDesktopServices>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QActionGroup>
#include <QClipboard>
#include <QMessageBox>
#include <QInputDialog>
#include <QFile>
#include <QFileIconProvider>
#include <QHeaderView>
#include <QKeySequence>
#include <QProcess>
#include <QStandardPaths>
#include <QDateTime>
#include <QStorageInfo>
#include <QStyle>
#include <QToolButton>
#include <QFrame>
#include <QLineEdit>
#include <QShortcut>
#include <QMimeData>
#include <QItemSelectionModel>
#include <QListWidget>
#include <QScrollArea>
#include <QButtonGroup>
#include <QAbstractItemView>
#include <QUrl>
#include <QDirIterator>
#include <QPushButton>
#include <QApplication>
#include <QSlider>
#include <QTextBrowser>
#include <QSettings>
#include <QPalette>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QSet>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QLocale>
#include <QSignalBlocker>
#include <algorithm>

static QString humanSize(qint64 bytes) {
    const char* units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    double v = (double)bytes;
    int u = 0;
    while (v >= 1024.0 && u < 4) { v /= 1024.0; ++u; }
    if (u == 0) return QString::number(bytes) + " B";
    return QString::number(v, 'f', v < 10 ? 1 : 0) + " " + units[u];
}

enum PaneRoles {
    FullPathRole = Qt::UserRole + 1,
    IsGroupRole = Qt::UserRole + 2,
    GroupKeyRole = Qt::UserRole + 3,
    SortNameRole = Qt::UserRole + 10,
    SortSizeRole = Qt::UserRole + 11,
    SortTypeRole = Qt::UserRole + 12,
    SortDateRole = Qt::UserRole + 13,
    IsDirRole = Qt::UserRole + 14
};

static QString dateGroupLabel(const QDateTime &dt) {
    if (!dt.isValid()) return QString("Desconhecido");
    const QDate d = dt.date();
    const QDate today = QDate::currentDate();
    if (d == today) return QString("Hoje");
    if (d == today.addDays(-1)) return QString("Ontem");

    QLocale pt("pt_BR");
    const QString weekday = pt.standaloneDayName(d.dayOfWeek(), QLocale::LongFormat).toLower();
    const QString month = pt.standaloneMonthName(d.month(), QLocale::LongFormat).toLower();
    if (!weekday.isEmpty() && !month.isEmpty()) {
        // Ex.: "quinta-feira, 18 de dezembro de 2026" (separado por dia)
        return QString("%1, %2 de %3 de %4").arg(weekday).arg(d.day()).arg(month).arg(d.year());
    }
    return d.toString("dd/MM/yyyy");
}

static int dateGroupRank(const QDateTime &dt) {
    if (!dt.isValid()) return 999999;
    const QDate d = dt.date();
    const QDate today = QDate::currentDate();
    return d.daysTo(today); // Hoje=0, Ontem=1, dias anteriores=2...
}



DolphinWindow::DolphinWindow(const QString &startPath, QWidget *parent)
    : QMainWindow(parent) {
    setupUi(startPath);
}

static void setupPaneView(QAbstractItemView *view) {
    view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    view->setEditTriggers(QAbstractItemView::EditKeyPressed | QAbstractItemView::SelectedClicked);
    view->setContextMenuPolicy(Qt::CustomContextMenu);
    view->setDragDropMode(QAbstractItemView::NoDragDrop);
    view->setDefaultDropAction(Qt::CopyAction);
    view->setDragEnabled(false);
    view->setAcceptDrops(false);
    view->setDropIndicatorShown(false);
    view->setFrameShape(QFrame::NoFrame);
}

class GroupHeaderDelegate : public QStyledItemDelegate {
public:
    explicit GroupHeaderDelegate(QObject *parent=nullptr)
        : QStyledItemDelegate(parent) {}

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const bool isGroup = index.data(IsGroupRole).toBool();
        if (!isGroup) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        painter->save();
        // Selection should not appear for group rows, but keep background clean.
        QRect r = option.rect.adjusted(10, 4, -10, -2);
        const QString text = index.data(Qt::DisplayRole).toString();

        QColor line = option.palette.color(QPalette::Mid);
        line.setAlpha(m_dark ? 110 : 90);
        QColor textColor = option.palette.color(QPalette::Text);
        textColor.setAlpha(225);

        QFont f = option.font;
        f.setBold(true);
        f.setPointSizeF(qMax(8.5, f.pointSizeF() * 0.95));
        painter->setFont(f);
        QFontMetrics fm(f);
        const QRect textRect = fm.boundingRect(r, Qt::AlignVCenter | Qt::AlignLeft, text);
        painter->setPen(textColor);
        painter->drawText(r, Qt::AlignVCenter | Qt::AlignLeft, text);

        const int lineY = r.center().y() + 1;
        const int x0 = textRect.right() + 12;
        if (x0 < r.right() - 10) {
            painter->setPen(QPen(line, 1));
            painter->drawLine(x0, lineY, r.right(), lineY);
        }
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const bool isGroup = index.data(IsGroupRole).toBool();
        const auto *lv = qobject_cast<const QListView*>(option.widget);
        const bool iconMode = lv && lv->viewMode() == QListView::IconMode;

        if (!isGroup) {
            if (iconMode) {
                // Provide stable tile size; QListView gridSize is disabled for grouped icon mode.
                const int icon = lv->iconSize().width() > 0 ? lv->iconSize().width() : 72;
                return QSize(qMax(112, icon + 56), qMax(96, icon + 44));
            }
            return QStyledItemDelegate::sizeHint(option, index);
        }

        QFont f = option.font;
        f.setBold(true);
        f.setPointSizeF(qMax(8.5, f.pointSizeF() * 0.95));
        QFontMetrics fm(f);
        int h = fm.height() + 18;
        int w = 260;
        if (const QAbstractItemView *view = qobject_cast<const QAbstractItemView*>(option.widget)) {
            if (view->viewport()) w = qMax(260, view->viewport()->width() - 8);
        } else if (option.widget) {
            w = qMax(260, option.widget->width() - 8);
        }
        // Full-row width in icon wrapping layout.
        return QSize(w, h);
    }

    void setDark(bool dark) { m_dark = dark; }

private:
    bool m_dark = false;
};

static QIcon bloodAppIcon() {
    // Blood Orca branding (icon only). Try local assets first.
    const QStringList candidates = {
        QCoreApplication::applicationDirPath() + "/../assets/blood-orca.png",
        QCoreApplication::applicationDirPath() + "/../assets/blood-orca.svg",
        QCoreApplication::applicationDirPath() + "/assets/blood-orca.png",
        QCoreApplication::applicationDirPath() + "/assets/blood-orca.svg",
        QCoreApplication::applicationDirPath() + "/blood-orca.png",
        QCoreApplication::applicationDirPath() + "/blood-orca.svg",
        QString("/home/marcell/Documentos/Projeto Padrão/blood-orca-gui/assets/blood-orca.png"),
        QString("/home/marcell/Documentos/Projeto Padrão/blood-orca-gui/assets/blood-orca.svg"),
        QString("/usr/share/icons/hicolor/512x512/apps/blood-orca.png"),
        QString("/usr/share/icons/hicolor/scalable/apps/blood-orca.svg"),
    };
    for (const QString &p : candidates) {
        if (QFileInfo::exists(p)) return QIcon(p);
    }
    return QIcon::fromTheme("system-file-manager");
}

static QString appStyleSheet(bool dark) {
    if (!dark) {
        const QString border = "#d7caca";
        const QString accent = "#c62828";
        const QString hover = "rgba(198,40,40,0.10)";
        const QString sel = "#f2d6d8";
        const QString base = "#ffffff";
        const QString panel = "#f7f5f5";
        const QString text = "#1e1e1e";
        return QString(
            "QMainWindow { background: %4; color: %7; }"
            "QWidget { color: %7; }"
            "QToolBar { spacing: 4px; padding: 4px 6px; border: 0; border-bottom: 1px solid %1; background: %4; color: %7; }"
            "QToolBar QLabel { color: %7; }"
            "QToolButton { padding: 4px; border-radius: 4px; color: %7; }"
            "QToolButton:hover { background: %2; }"
            "QLineEdit { padding: 5px 8px; border: 1px solid %1; border-radius: 6px; background: %3; color: %7; selection-background-color: #c62828; selection-color: #ffffff; }"
            "QLineEdit:focus { border: 1px solid %5; }"
            "QStatusBar { border-top: 1px solid %1; background: %4; color: %7; }"
            "QStatusBar QLabel { color: %7; }"
            "QListWidget { background: %4; border: none; outline: 0; color: %7; }"
            "QListWidget::item { padding: 5px 8px; border-radius: 4px; margin: 1px 4px; color: %7; }"
            "QListWidget::item:selected { background: %6; color: %7; }"
            "QListWidget::item:hover:!selected { background: %2; }"
            "QTreeView, QListView { background: %3; border: 0; color: %7; selection-background-color: #d96a6f; selection-color: #ffffff; }"
            "QTreeView::item, QListView::item { color: %7; }"
            "QTreeView::item:selected, QListView::item:selected { background: #d96a6f; color: #ffffff; }"
            "QHeaderView { background: %4; color: %7; }"
            "QHeaderView::section { padding: 5px 6px; border: 0; border-bottom: 1px solid %1; border-right: 1px solid %1; background: %4; color: %7; }"
            "QMenuBar { background: %4; border-bottom: 1px solid %1; color: %7; }"
            "QMenuBar::item { color: %7; padding: 4px 8px; background: transparent; }"
            "QMenuBar::item:selected { background: %2; color: %7; }"
            "QMenu { background: %3; color: %7; border: 1px solid %1; }"
            "QMenu::item { padding: 5px 20px; color: %7; }"
            "QMenu::item:selected { background: %6; color: %7; }"
            "QMenu::separator { height: 1px; background: %1; margin: 4px 6px; }"
            "QTextBrowser { background: %4; border: 0; border-left: 1px solid %1; color: %7; }"
            "QLabel { color: %7; }"
            "QSplitter::handle { background: %1; }"
            "QSlider::groove:horizontal { height: 4px; background: #d8caca; border-radius: 2px; }"
            "QSlider::handle:horizontal { background: %5; width: 12px; margin: -4px 0; border-radius: 6px; }"
        ).arg(border, hover, base, panel, accent, sel, text);
    }

    const QString border = "#5a3a3d";
    const QString accent = "#e57373";
    const QString hover = "rgba(229,115,115,0.16)";
    const QString sel = "#7a2a30";
    const QString base = "#1a1415";      // main file view
    const QString panel = "#21191a";     // side/status/toolbar
    const QString text = "#f5f0f0";
    const QString muted = "#dccfcf";
    return QString(
        "QMainWindow { background: %4; color: %7; }"
        "QWidget { color: %7; }"
        "QToolBar { spacing: 4px; padding: 4px 6px; border: 0; border-bottom: 1px solid %1; background: %4; color: %7; }"
        "QToolBar QLabel { color: %7; background: transparent; }"
        "QToolButton { padding: 4px; border-radius: 4px; color: %7; background: transparent; }"
        "QToolButton:hover { background: %2; }"
        "QToolButton:pressed { background: %6; }"
        "QToolButton:checked { background: %6; }"
        "QLineEdit { padding: 5px 8px; border: 1px solid %1; border-radius: 6px; background: %3; color: %7; selection-background-color: #b74a52; selection-color: #ffffff; }"
        "QLineEdit:focus { border: 1px solid %5; }"
        "QStatusBar { border-top: 1px solid %1; background: %4; color: %8; }"
        "QStatusBar QLabel { color: %8; background: transparent; }"
        "QListWidget { background: %4; border: none; outline: 0; color: %7; }"
        "QListWidget::item { padding: 5px 8px; border-radius: 4px; margin: 1px 4px; color: %7; background: transparent; }"
        "QListWidget::item:selected { background: %6; color: #ffffff; }"
        "QListWidget::item:hover:!selected { background: %2; color: %7; }"
        "QTreeView, QListView { background: %3; alternate-background-color: #201718; border: 0; color: %7; outline: 0; selection-background-color: #8a2f36; selection-color: #ffffff; }"
        "QTreeView::item, QListView::item { color: %7; padding: 2px 2px; }"
        "QTreeView::item:selected, QListView::item:selected { background: #8a2f36; color: #ffffff; }"
        "QTreeView::item:hover:!selected, QListView::item:hover:!selected { background: %2; }"
        "QHeaderView { background: %4; color: %7; }"
        "QHeaderView::section { padding: 6px 8px; border: 0; border-right: 1px solid %1; border-bottom: 1px solid %1; background: %4; color: %7; }"
        "QTableCornerButton::section { background: %4; border: 0; border-bottom: 1px solid %1; }"
        "QMenuBar { background: %4; border-bottom: 1px solid %1; color: %7; }"
        "QMenuBar::item { background: transparent; color: %7; padding: 4px 8px; }"
        "QMenuBar::item:selected { background: %2; color: #ffffff; }"
        "QMenuBar::item:pressed { background: %6; color: #ffffff; }"
        "QMenu { background: #241a1b; color: %7; border: 1px solid %1; }"
        "QMenu::item { padding: 6px 24px; color: %7; background: transparent; }"
        "QMenu::item:selected { background: %6; color: #ffffff; }"
        "QMenu::item:disabled { color: #9a8688; }"
        "QMenu::separator { height: 1px; background: %1; margin: 4px 8px; }"
        "QTextBrowser { background: %4; border: 0; border-left: 1px solid %1; color: %7; selection-background-color: #8a2f36; selection-color: #ffffff; }"
        "QLabel { color: %7; background: transparent; }"
        "QScrollBar:vertical { background: %4; width: 10px; margin: 0; border: 0; }"
        "QScrollBar::handle:vertical { background: #6a4a4d; min-height: 24px; border-radius: 4px; }"
        "QScrollBar::handle:vertical:hover { background: #8a5a5d; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; border: 0; background: transparent; }"
        "QScrollBar:horizontal { background: %4; height: 10px; margin: 0; border: 0; }"
        "QScrollBar::handle:horizontal { background: #6a4a4d; min-width: 24px; border-radius: 4px; }"
        "QScrollBar::handle:horizontal:hover { background: #8a5a5d; }"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; border: 0; background: transparent; }"
        "QSplitter { background: %4; }"
        "QSplitter::handle { background: %1; }"
        "QSlider::groove:horizontal { height: 4px; background: #5a3a3d; border-radius: 2px; }"
        "QSlider::handle:horizontal { background: %5; width: 12px; margin: -4px 0; border-radius: 6px; }"
        "QSlider::sub-page:horizontal { background: #a84a52; border-radius: 2px; }"
        "QToolTip { color: %7; background: #2a1e1f; border: 1px solid %1; padding: 4px; }"
        "QMessageBox { background: %4; color: %7; }"
        "QPushButton { color: %7; background: #2a1f20; border: 1px solid %1; padding: 5px 10px; border-radius: 4px; }"
        "QPushButton:hover { background: %6; }"
        "QPushButton:pressed { background: #8a2f36; }"
    ).arg(border, hover, base, panel, accent, sel, text, muted);
}


bool DolphinWindow::isGroupIndex(const QModelIndex &index) const {
    return index.isValid() && index.data(IsGroupRole).toBool();
}

QString DolphinWindow::itemPathFromIndex(const QModelIndex &index) const {
    if (!index.isValid() || isGroupIndex(index)) return QString();
    return index.data(FullPathRole).toString();
}

void DolphinWindow::scheduleRefresh() {
    if (m_refreshTimer) m_refreshTimer->start();
}

void DolphinWindow::refreshCurrentViews() {
    rebuildPaneModel(m_pane1);
    if (m_split) rebuildPaneModel(m_pane2);
    updateStatus();
    if (m_infoPanel && m_infoPanel->isVisible()) showInfoForSelection();
}

void DolphinWindow::rebuildAllModels() {
    rebuildPaneModel(m_pane1);
    rebuildPaneModel(m_pane2);
}

static QList<QStandardItem*> makeRow(const QFileInfo &fi, const QIcon &icon) {
    auto *nameItem = new QStandardItem(icon, fi.fileName());
    const QString path = fi.absoluteFilePath();
    nameItem->setData(path, FullPathRole);
    nameItem->setData(false, IsGroupRole);
    nameItem->setData(fi.fileName().toLower(), SortNameRole);
    nameItem->setData(fi.isDir() ? -1LL : fi.size(), SortSizeRole);
    nameItem->setData(fi.isDir() ? QString("000_pasta") : fi.suffix().toLower() + " " + fi.fileName().toLower(), SortTypeRole);
    nameItem->setData(fi.lastModified().toMSecsSinceEpoch(), SortDateRole);
    nameItem->setData(fi.isDir(), IsDirRole);
    nameItem->setEditable(true);
    nameItem->setToolTip(fi.fileName());

    auto *sizeItem = new QStandardItem(fi.isDir() ? QString() : humanSize(fi.size()));
    sizeItem->setData(path, FullPathRole);
    sizeItem->setData(false, IsGroupRole);
    sizeItem->setData(fi.isDir() ? -1LL : fi.size(), SortSizeRole);
    sizeItem->setEditable(false);
    sizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

    QString type = fi.isDir() ? QString("Pasta") : (fi.suffix().isEmpty() ? QString("Arquivo") : fi.suffix().toUpper() + QString(" arquivo"));
    auto *typeItem = new QStandardItem(type);
    typeItem->setData(path, FullPathRole);
    typeItem->setData(false, IsGroupRole);
    typeItem->setData(fi.isDir() ? QString("000_pasta") : fi.suffix().toLower(), SortTypeRole);
    typeItem->setEditable(false);

    auto *dateItem = new QStandardItem(fi.lastModified().toString("dd/MM/yyyy HH:mm"));
    dateItem->setData(path, FullPathRole);
    dateItem->setData(false, IsGroupRole);
    dateItem->setData(fi.lastModified().toMSecsSinceEpoch(), SortDateRole);
    dateItem->setEditable(false);

    return {nameItem, sizeItem, typeItem, dateItem};
}

static QList<QStandardItem*> makeGroupRow(const QString &label, int columnCount) {
    QList<QStandardItem*> row;
    for (int c = 0; c < columnCount; ++c) {
        auto *it = new QStandardItem(c == 0 ? label : QString());
        it->setData(true, IsGroupRole);
        it->setData(label, GroupKeyRole);
        it->setEditable(false);
        it->setSelectable(false);
        it->setEnabled(true);
        if (c == 0) {
            QFont f = it->font();
            f.setBold(true);
            it->setFont(f);
        }
        row << it;
    }
    return row;
}

void DolphinWindow::rebuildPaneModel(FilePane &pane) {
    if (!pane.viewModel) return;

    const QString panePath = pane.path.isEmpty() ? m_currentPath : pane.path;
    QDir dir(panePath);
    if (!dir.exists()) {
        pane.viewModel->removeRows(0, pane.viewModel->rowCount());
        return;
    }

    QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
    if (m_showHidden) filters |= QDir::Hidden;
    QFileInfoList entries = dir.entryInfoList(filters);

    // name filter
    if (!m_nameFilter.isEmpty()) {
        QFileInfoList filtered;
        filtered.reserve(entries.size());
        for (const QFileInfo &fi : entries) {
            if (fi.fileName().contains(m_nameFilter, Qt::CaseInsensitive)) filtered.append(fi);
        }
        entries = filtered;
    }

    const int col = m_sortColumn;
    const Qt::SortOrder order = m_sortOrder;
    const bool dirsFirst = m_dirsFirst;

    std::sort(entries.begin(), entries.end(), [&](const QFileInfo &a, const QFileInfo &b) {
        if (dirsFirst) {
            if (a.isDir() != b.isDir()) return a.isDir();
        }
        int cmp = 0;
        switch (col) {
            case 1: { // size
                const qint64 sa = a.isDir() ? -1 : a.size();
                const qint64 sb = b.isDir() ? -1 : b.size();
                if (sa < sb) cmp = -1; else if (sa > sb) cmp = 1;
                break;
            }
            case 2: { // type
                const QString ta = a.isDir() ? QString() : a.suffix().toLower();
                const QString tb = b.isDir() ? QString() : b.suffix().toLower();
                cmp = QString::localeAwareCompare(ta, tb);
                break;
            }
            case 3: { // date
                const qint64 da = a.lastModified().toMSecsSinceEpoch();
                const qint64 db = b.lastModified().toMSecsSinceEpoch();
                if (da < db) cmp = -1; else if (da > db) cmp = 1;
                break;
            }
            case 0:
            default:
                cmp = QString::localeAwareCompare(a.fileName().toLower(), b.fileName().toLower());
                break;
        }
        if (cmp == 0) cmp = QString::localeAwareCompare(a.fileName().toLower(), b.fileName().toLower());
        if (order == Qt::DescendingOrder) cmp = -cmp;
        // When dirsFirst is on and descending, keep dirs first still.
        if (dirsFirst && a.isDir() != b.isDir()) return a.isDir();
        return cmp < 0;
    });

    // Preserve selection by path.
    QSet<QString> selectedPaths;
    auto saveSelection = [&](QAbstractItemView *view) {
        if (!view || !view->selectionModel()) return;
        const auto indexes = view->selectionModel()->selectedIndexes();
        for (const QModelIndex &idx : indexes) {
            if (idx.column() != 0) continue;
            const QString p = idx.data(FullPathRole).toString();
            if (!p.isEmpty() && !idx.data(IsGroupRole).toBool()) selectedPaths.insert(p);
        }
    };
    // Save selection from both views to be safe.
    saveSelection(pane.details);
    saveSelection(pane.icons);

    pane.viewModel->setColumnCount(4);
    pane.viewModel->setHorizontalHeaderLabels({"Nome", "Tamanho", "Tipo", "Modificado"});
    pane.viewModel->removeRows(0, pane.viewModel->rowCount());
    pane.viewModel->setRowCount(0);

    QFileIconProvider iconProvider;

    auto appendEntry = [&](const QFileInfo &fi) {
        const QIcon icon = iconProvider.icon(fi);
        pane.viewModel->appendRow(makeRow(fi, icon));
    };

    if (m_groupByDate) {
        struct Group { QString key; QString label; int rank; QList<QFileInfo> items; };
        QVector<Group> groups;
        QHash<QString,int> pos;
        for (const QFileInfo &fi : entries) {
            const QDateTime dt = fi.lastModified();
            const QString label = dateGroupLabel(dt);
            const int rank = dateGroupRank(dt);
            // key by rank+label to keep stable
            const QString key = QString::number(rank).rightJustified(6, '0') + "|" + label;
            int idx = pos.value(key, -1);
            if (idx < 0) {
                Group g; g.key = key; g.label = label; g.rank = rank; g.items.append(fi);
                pos.insert(key, groups.size());
                groups.append(g);
            } else {
                groups[idx].items.append(fi);
            }
        }
        std::sort(groups.begin(), groups.end(), [](const Group &a, const Group &b){
            if (a.rank != b.rank) return a.rank < b.rank;
            return a.label < b.label;
        });

        for (const Group &g : groups) {
            pane.viewModel->appendRow(makeGroupRow(g.label, pane.viewModel->columnCount()));
            for (const QFileInfo &fi : g.items) appendEntry(fi);
        }
    } else {
        for (const QFileInfo &fi : entries) appendEntry(fi);
    }

    // Restore selection
    auto restoreSelection = [&](QAbstractItemView *view) {
        if (!view || !view->selectionModel()) return;
        QItemSelectionModel *sel = view->selectionModel();
        sel->clearSelection();
        for (int r = 0; r < pane.viewModel->rowCount(); ++r) {
            QModelIndex idx = pane.viewModel->index(r, 0);
            if (!idx.isValid()) continue;
            if (idx.data(IsGroupRole).toBool()) continue;
            const QString p = idx.data(FullPathRole).toString();
            if (selectedPaths.contains(p)) {
                sel->select(idx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
                sel->setCurrentIndex(idx, QItemSelectionModel::NoUpdate);
            }
        }
    };
    restoreSelection(pane.details);
    restoreSelection(pane.icons);
}
void DolphinWindow::setupUi(const QString &startPath) {
    setWindowTitle("Blood Orca");
    resize(1220, 740);
    setWindowIcon(bloodAppIcon());

    m_watcher = new QFileSystemWatcher(this);
    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(true);
    m_refreshTimer->setInterval(150);
    connect(m_refreshTimer, &QTimer::timeout, this, &DolphinWindow::refreshCurrentViews);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString&){ scheduleRefresh(); });
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString&){ scheduleRefresh(); });

    m_toolBar = addToolBar("Principal");
    m_toolBar->setMovable(false);
    m_toolBar->setIconSize(QSize(22, 22));
    m_toolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_toolBar->setContextMenuPolicy(Qt::PreventContextMenu);

    // Menu bar visible by default (Dolphin-like), can be toggled.
    menuBar()->setVisible(true);
    setMouseTracking(true);

    m_backAct = m_toolBar->addAction(QIcon::fromTheme("go-previous"), "Voltar");
    m_backAct->setToolTip("Voltar (Alt+Esquerda)");
    connect(m_backAct, &QAction::triggered, this, &DolphinWindow::goBack);

    m_forwardAct = m_toolBar->addAction(QIcon::fromTheme("go-next"), "Avançar");
    m_forwardAct->setToolTip("Avançar (Alt+Direita)");
    connect(m_forwardAct, &QAction::triggered, this, &DolphinWindow::goForward);

    QAction *recentAct = m_toolBar->addAction(QIcon::fromTheme("view-history"), "Recentes");
    recentAct->setToolTip("Recentes");
    QMenu *recentMenu = new QMenu(this);
    recentMenu->addAction("(histórico visual completo em etapa futura)");
    recentAct->setMenu(recentMenu);

    m_upAct = m_toolBar->addAction(QIcon::fromTheme("go-up"), "Acima");
    m_upAct->setToolTip("Pasta superior (Alt+Cima)");
    connect(m_upAct, &QAction::triggered, this, &DolphinWindow::goUp);

    m_toolBar->addSeparator();

    // Location bar: breadcrumb + editable path stacked
    m_locationStack = new QStackedWidget(this);
    m_locationStack->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_locationStack->setMaximumHeight(34);

    m_breadcrumbWidget = new QWidget(this);
    m_breadcrumbLayout = new QHBoxLayout(m_breadcrumbWidget);
    m_breadcrumbLayout->setContentsMargins(4, 0, 4, 0);
    m_breadcrumbLayout->setSpacing(2);
    m_breadcrumbLayout->addStretch(1);

    m_pathEdit = new QLineEdit(this);
    m_pathEdit->setPlaceholderText("Local...");
    connect(m_pathEdit, &QLineEdit::returnPressed, this, &DolphinWindow::pathEdited);

    m_locationStack->addWidget(m_breadcrumbWidget);
    m_locationStack->addWidget(m_pathEdit);
    m_locationStack->setCurrentIndex(0);
    m_toolBar->addWidget(m_locationStack);

    m_editPathAct = m_toolBar->addAction(QIcon::fromTheme("edit-entry"), "Editar local");
    m_editPathAct->setCheckable(true);
    m_editPathAct->setToolTip("Editar caminho (Ctrl+L)");
    connect(m_editPathAct, &QAction::triggered, this, &DolphinWindow::togglePathEditor);

    QWidget *spacer = new QWidget(this);
    spacer->setFixedWidth(8);
    m_toolBar->addWidget(spacer);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText("Filtrar por nome...");
    m_filterEdit->setClearButtonEnabled(true);
    m_filterEdit->setMaximumWidth(280);
    m_filterEdit->setMinimumWidth(160);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &DolphinWindow::applyFilter);
    m_toolBar->addWidget(m_filterEdit);

    m_toolBar->addSeparator();

    m_iconsAct = m_toolBar->addAction(QIcon::fromTheme("view-list-icons"), "Ícones");
    m_iconsAct->setCheckable(true);
    m_iconsAct->setToolTip("Modo ícones (Ctrl+1)");
    connect(m_iconsAct, &QAction::triggered, this, &DolphinWindow::setIconsView);

    m_compactAct = m_toolBar->addAction(QIcon::fromTheme("view-list-details"), "Compacto");
    m_compactAct->setCheckable(true);
    m_compactAct->setToolTip("Modo compacto (Ctrl+2)");
    connect(m_compactAct, &QAction::triggered, this, &DolphinWindow::setCompactView);

    m_detailsAct = m_toolBar->addAction(QIcon::fromTheme("view-list-tree"), "Detalhes");
    m_detailsAct->setCheckable(true);
    m_detailsAct->setChecked(true);
    m_detailsAct->setToolTip("Modo detalhes (Ctrl+3)");
    connect(m_detailsAct, &QAction::triggered, this, &DolphinWindow::setDetailsView);

    m_toolBar->addSeparator();
    m_splitAct = m_toolBar->addAction(QIcon::fromTheme("view-split-left-right"), "Dividir");
    m_splitAct->setCheckable(true);
    m_splitAct->setToolTip("Dividir visão (F3)");
    connect(m_splitAct, &QAction::triggered, this, &DolphinWindow::toggleSplit);

    m_toolBar->addSeparator();
    m_toolBar->addWidget(new QLabel("Zoom", this));
    m_zoomSlider = new QSlider(Qt::Horizontal, this);
    m_zoomSlider->setRange(72, 160);
    m_zoomSlider->setValue(96);
    m_zoomSlider->setFixedWidth(110);
    m_zoomSlider->setToolTip("Tamanho dos ícones");
    connect(m_zoomSlider, &QSlider::valueChanged, this, &DolphinWindow::updateZoom);
    m_toolBar->addWidget(m_zoomSlider);

    QAction *menuAct = m_toolBar->addAction(QIcon::fromTheme("open-menu"), "Menu");

    // File view uses per-pane QStandardItemModel (rebuilt from directory contents)
    // so we can show Dolphin-like date group headers.

    // Places panel
    m_placesPanel = new QWidget(this);
    m_placesPanel->setMinimumWidth(190);
    m_placesPanel->setMaximumWidth(320);
    QVBoxLayout *placesLayout = new QVBoxLayout(m_placesPanel);
    placesLayout->setContentsMargins(0,0,0,0);
    placesLayout->setSpacing(0);

    QLabel *placesTitle = new QLabel("  Locais");
    QFont f = placesTitle->font(); f.setBold(true);
    placesTitle->setFont(f);
    placesTitle->setStyleSheet("padding: 8px 8px;");
    placesLayout->addWidget(placesTitle);

    m_placesList = new QListWidget(this);
    m_placesList->setFrameShape(QFrame::NoFrame);
    m_placesList->setIconSize(QSize(16,16));
    m_placesList->setSpacing(1);
    m_placesList->setUniformItemSizes(true);
    m_placesList->setMouseTracking(true);
    m_placesList->setAlternatingRowColors(false);
    connect(m_placesList, &QListWidget::itemClicked, this, &DolphinWindow::onPlaceActivated);
    placesLayout->addWidget(m_placesList, 1);

    // Views
    m_splitter = new QSplitter(this);
    m_splitter->setOrientation(Qt::Horizontal);

    auto buildPane = [this](FilePane &pane) {
        pane.container = new QWidget(this);
        QVBoxLayout *lay = new QVBoxLayout(pane.container);
        lay->setContentsMargins(0,0,0,0);
        lay->setSpacing(0);

        pane.viewModel = new QStandardItemModel(this);
        pane.viewModel->setColumnCount(4);
        pane.viewModel->setHorizontalHeaderLabels({"Nome", "Tamanho", "Tipo", "Modificado"});

        pane.details = new QTreeView(pane.container);
        setupPaneView(pane.details);
        pane.details->setModel(pane.viewModel);
        pane.details->setRootIsDecorated(false);
        pane.details->setItemsExpandable(false);
        pane.details->setSortingEnabled(false); // sorting handled when rebuilding grouped model
        pane.details->setAlternatingRowColors(false);
        pane.details->setStyleSheet("QTreeView { outline: 0; } QTreeView::item { padding: 2px 4px; }");
        pane.details->setAllColumnsShowFocus(true);
        pane.details->setSelectionBehavior(QAbstractItemView::SelectRows);
        pane.details->setUniformRowHeights(false);
        pane.details->header()->setStretchLastSection(false);
        pane.details->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        pane.details->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        pane.details->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        pane.details->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
        pane.details->setColumnWidth(0, 440);
        pane.details->setItemDelegateForColumn(0, new GroupHeaderDelegate(pane.details));

        pane.icons = new QListView(pane.container);
        setupPaneView(pane.icons);
        pane.icons->setModel(pane.viewModel);
        pane.icons->setModelColumn(0);
        pane.icons->setViewMode(QListView::IconMode);
        pane.icons->setResizeMode(QListView::Adjust);
        pane.icons->setWrapping(true);
        pane.icons->setSpacing(14);
        pane.icons->setIconSize(QSize(72, 72));
        pane.icons->setGridSize(QSize(128, 108));
        pane.icons->setUniformItemSizes(false);
        pane.icons->setWordWrap(true);
        pane.icons->setTextElideMode(Qt::ElideRight);
        pane.icons->setStyleSheet("QListView { outline: 0; }");
        pane.icons->setItemDelegate(new GroupHeaderDelegate(pane.icons));

        lay->addWidget(pane.details, 1);
        lay->addWidget(pane.icons, 1);
        pane.icons->hide();

        connect(pane.details, &QTreeView::doubleClicked, this, &DolphinWindow::activateIndex);
        connect(pane.icons, &QListView::doubleClicked, this, &DolphinWindow::activateIndex);
        connect(pane.details, &QWidget::customContextMenuRequested, this, &DolphinWindow::showContextMenu);
        connect(pane.icons, &QWidget::customContextMenuRequested, this, &DolphinWindow::showContextMenu);
        connect(pane.details->selectionModel(), &QItemSelectionModel::selectionChanged, this, &DolphinWindow::selectionChanged);
        connect(pane.icons->selectionModel(), &QItemSelectionModel::selectionChanged, this, &DolphinWindow::selectionChanged);
        connect(pane.details, &QTreeView::clicked, this, [this, &pane](const QModelIndex&){ setActivePane(&pane == &m_pane1 ? 0 : 1); });
        connect(pane.icons, &QListView::clicked, this, [this, &pane](const QModelIndex&){ setActivePane(&pane == &m_pane1 ? 0 : 1); });

        // mouse back/forward support on the views
        pane.details->viewport()->installEventFilter(this);
        pane.icons->viewport()->installEventFilter(this);
        pane.details->viewport()->setMouseTracking(false);
        pane.icons->viewport()->setMouseTracking(false);
    };

    buildPane(m_pane1);
    buildPane(m_pane2);
    m_pane2.container->hide();

    m_viewsSplitter = new QSplitter(Qt::Horizontal, this);
    m_viewsSplitter->addWidget(m_pane1.container);
    m_viewsSplitter->addWidget(m_pane2.container);
    m_viewsSplitter->setStretchFactor(0, 1);
    m_viewsSplitter->setStretchFactor(1, 1);
    m_viewsSplitter->setChildrenCollapsible(false);

    // Info panel (Dolphin-like details panel, simple)
    m_infoPanel = new QWidget(this);
    m_infoPanel->setMinimumWidth(220);
    m_infoPanel->setMaximumWidth(360);
    QVBoxLayout *infoLay = new QVBoxLayout(m_infoPanel);
    infoLay->setContentsMargins(0,0,0,0);
    infoLay->setSpacing(0);
    QLabel *infoTitle = new QLabel("  Informações");
    QFont infoFont = infoTitle->font(); infoFont.setBold(true);
    infoTitle->setFont(infoFont);
    infoTitle->setStyleSheet("padding: 8px 8px;");
    infoLay->addWidget(infoTitle);
    m_infoView = new QTextBrowser(this);
    m_infoView->setFrameShape(QFrame::NoFrame);
    m_infoView->setOpenExternalLinks(false);
    m_infoView->setStyleSheet("padding: 8px; background: transparent;");
    infoLay->addWidget(m_infoView, 1);
    m_infoPanel->hide();

    QSplitter *rightSplitter = new QSplitter(Qt::Horizontal, this);
    rightSplitter->addWidget(m_viewsSplitter);
    rightSplitter->addWidget(m_infoPanel);
    rightSplitter->setStretchFactor(0, 1);
    rightSplitter->setStretchFactor(1, 0);
    rightSplitter->setChildrenCollapsible(false);

    m_splitter->addWidget(m_placesPanel);
    m_splitter->addWidget(rightSplitter);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({220, 1000});
    m_splitter->setChildrenCollapsible(false);
    setCentralWidget(m_splitter);

    // Status bar
    m_statusLeft = new QLabel(this);
    m_statusRight = new QLabel(this);
    statusBar()->addWidget(m_statusLeft, 1);
    statusBar()->addPermanentWidget(m_statusRight);

    setupMenus();

    // Hook hamburger menu to menu bar menus
    QMenu *hamburger = new QMenu(this);
    for (QAction *a : menuBar()->actions()) {
        if (a->menu()) hamburger->addMenu(a->menu());
    }
    menuAct->setMenu(hamburger);

    setupPlaces();

    // shortcuts
    new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_L), this, [this](){ m_editPathAct->setChecked(true); togglePathEditor(); m_pathEdit->setFocus(); m_pathEdit->selectAll(); });
    new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_F), this, [this](){ m_filterEdit->setFocus(); m_filterEdit->selectAll(); });
    new QShortcut(QKeySequence(Qt::Key_F5), this, [this](){ doRefresh(); });
    new QShortcut(QKeySequence(Qt::Key_Delete), this, [this](){ doDeleteToTrash(); });
    new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Delete), this, [this](){ doDeletePermanent(); });
    new QShortcut(QKeySequence(Qt::Key_F2), this, [this](){ doRename(); });
    new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_C), this, [this](){ doCopy(); });
    new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_X), this, [this](){ doCut(); });
    new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_V), this, [this](){ doPaste(); });
    new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_H), this, [this](){ toggleHidden(!m_showHidden); });
    new QShortcut(QKeySequence(Qt::Key_Backspace), this, [this](){ goUp(); });
    new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Home), this, [this](){ goHome(); });
    new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_1), this, [this](){ setIconsView(); });
    new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_2), this, [this](){ setCompactView(); });
    new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_3), this, [this](){ setDetailsView(); });
    new QShortcut(QKeySequence(Qt::Key_Escape), this, [this](){
        if (m_locationStack->currentIndex() == 1) { m_editPathAct->setChecked(false); togglePathEditor(); }
        else { m_filterEdit->clear(); m_filterEdit->clearFocus(); }
    });

    QString start = startPath.isEmpty() ? QDir::homePath() : startPath;
    QFileInfo fi(start);
    if (!fi.exists() || !fi.isDir()) start = QDir::homePath();
    m_pane1.path = QDir(start).absolutePath();
    m_pane2.path = QDir::homePath();
    m_currentPath = m_pane1.path;

    restoreSettings();
    applyTheme(m_darkMode);
    applyZoom(m_zoom);
    updateSortIndicator();

    navigateTo(m_currentPath, false);
    // ensure selected view mode is applied (icons by default)
    if (m_viewMode == ViewMode::Icons) setIconsView();
    else if (m_viewMode == ViewMode::Compact) setCompactView();
    else setDetailsView();
    updateViewModeActions();
    if (m_infoPanel && m_infoPanel->isVisible()) showInfoForSelection();
}

void DolphinWindow::setupMenus() {
    QMenu *fileMenu = menuBar()->addMenu("Arquivo");
    QAction *newWin = fileMenu->addAction(QIcon::fromTheme("window-new"), "Nova janela");
    newWin->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_N));
    connect(newWin, &QAction::triggered, this, [this](){
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {m_currentPath});
    });
    QAction *newTab = fileMenu->addAction("Nova aba");
    newTab->setShortcut(QKeySequence::AddTab);
    newTab->setEnabled(false); // abas completas: próxima etapa
    QAction *newFolder = fileMenu->addAction(QIcon::fromTheme("folder-new"), "Criar pasta...");
    newFolder->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N));
    connect(newFolder, &QAction::triggered, this, &DolphinWindow::doNewFolder);
    fileMenu->addSeparator();
    QAction *openTerm = fileMenu->addAction(QIcon::fromTheme("utilities-terminal"), "Abrir terminal aqui");
    openTerm->setShortcut(QKeySequence(Qt::Key_F4));
    connect(openTerm, &QAction::triggered, this, &DolphinWindow::doOpenTerminal);
    fileMenu->addSeparator();
    QAction *quitAct = fileMenu->addAction(QIcon::fromTheme("application-exit"), "Sair");
    quitAct->setShortcut(QKeySequence::Quit);
    connect(quitAct, &QAction::triggered, this, &QWidget::close);

    QMenu *editMenu = menuBar()->addMenu("Editar");
    QAction *copyAct = editMenu->addAction(QIcon::fromTheme("edit-copy"), "Copiar");
    copyAct->setShortcut(QKeySequence::Copy);
    connect(copyAct, &QAction::triggered, this, &DolphinWindow::doCopy);
    QAction *cutAct = editMenu->addAction(QIcon::fromTheme("edit-cut"), "Recortar");
    cutAct->setShortcut(QKeySequence::Cut);
    connect(cutAct, &QAction::triggered, this, &DolphinWindow::doCut);
    QAction *pasteAct = editMenu->addAction(QIcon::fromTheme("edit-paste"), "Colar");
    pasteAct->setShortcut(QKeySequence::Paste);
    connect(pasteAct, &QAction::triggered, this, &DolphinWindow::doPaste);
    editMenu->addSeparator();
    QAction *renameAct = editMenu->addAction(QIcon::fromTheme("edit-rename"), "Renomear...");
    renameAct->setShortcut(QKeySequence(Qt::Key_F2));
    connect(renameAct, &QAction::triggered, this, &DolphinWindow::doRename);
    QAction *trashAct = editMenu->addAction(QIcon::fromTheme("user-trash"), "Mover para a Lixeira");
    trashAct->setShortcut(QKeySequence::Delete);
    connect(trashAct, &QAction::triggered, this, &DolphinWindow::doDeleteToTrash);
    QAction *delAct = editMenu->addAction(QIcon::fromTheme("edit-delete"), "Excluir permanentemente");
    delAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Delete));
    connect(delAct, &QAction::triggered, this, &DolphinWindow::doDeletePermanent);
    editMenu->addSeparator();
    QAction *selAll = editMenu->addAction("Selecionar tudo");
    selAll->setShortcut(QKeySequence::SelectAll);
    connect(selAll, &QAction::triggered, this, [this](){
        if (auto *v = activeView()) v->selectAll();
    });

    QMenu *viewMenu = menuBar()->addMenu("Exibir");
    QAction *icons = viewMenu->addAction(QIcon::fromTheme("view-list-icons"), "Ícones");
    icons->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_1));
    connect(icons, &QAction::triggered, this, &DolphinWindow::setIconsView);
    QAction *compact = viewMenu->addAction(QIcon::fromTheme("view-list-details"), "Compacto");
    compact->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_2));
    connect(compact, &QAction::triggered, this, &DolphinWindow::setCompactView);
    QAction *details = viewMenu->addAction(QIcon::fromTheme("view-list-tree"), "Detalhes");
    details->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_3));
    connect(details, &QAction::triggered, this, &DolphinWindow::setDetailsView);
    viewMenu->addSeparator();

    QMenu *sortMenu = viewMenu->addMenu("Ordenar por");
    QActionGroup *sortGroup = new QActionGroup(this);
    m_sortNameAct = sortMenu->addAction("Nome");
    m_sortNameAct->setCheckable(true); m_sortNameAct->setChecked(true); sortGroup->addAction(m_sortNameAct);
    connect(m_sortNameAct, &QAction::triggered, this, &DolphinWindow::setSortByName);
    m_sortSizeAct = sortMenu->addAction("Tamanho");
    m_sortSizeAct->setCheckable(true); sortGroup->addAction(m_sortSizeAct);
    connect(m_sortSizeAct, &QAction::triggered, this, &DolphinWindow::setSortBySize);
    m_sortTypeAct = sortMenu->addAction("Tipo");
    m_sortTypeAct->setCheckable(true); sortGroup->addAction(m_sortTypeAct);
    connect(m_sortTypeAct, &QAction::triggered, this, &DolphinWindow::setSortByType);
    m_sortDateAct = sortMenu->addAction("Data de modificação");
    m_sortDateAct->setCheckable(true); sortGroup->addAction(m_sortDateAct);
    connect(m_sortDateAct, &QAction::triggered, this, &DolphinWindow::setSortByDate);
    sortMenu->addSeparator();
    m_sortDescAct = sortMenu->addAction("Decrescente");
    m_sortDescAct->setCheckable(true);
    connect(m_sortDescAct, &QAction::toggled, this, &DolphinWindow::toggleSortDescending);
    m_sortDirsFirstAct = sortMenu->addAction("Pastas primeiro");
    m_sortDirsFirstAct->setCheckable(true);
    m_sortDirsFirstAct->setChecked(true);
    connect(m_sortDirsFirstAct, &QAction::toggled, this, &DolphinWindow::toggleSortDirsFirst);

    viewMenu->addSeparator();
    m_groupByDateAct = viewMenu->addAction("Agrupar por data");
    m_groupByDateAct->setCheckable(true);
    m_groupByDateAct->setChecked(m_groupByDate);
    connect(m_groupByDateAct, &QAction::toggled, this, &DolphinWindow::toggleGroupByDate);

    QAction *hidden = viewMenu->addAction("Mostrar arquivos ocultos");
    hidden->setCheckable(true);
    hidden->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_H));
    connect(hidden, &QAction::toggled, this, &DolphinWindow::toggleHidden);

    QAction *previewAct = viewMenu->addAction("Mostrar prévia na dica");
    previewAct->setCheckable(false);
    previewAct->setEnabled(false);

    viewMenu->addSeparator();
    QMenu *panelsMenu = viewMenu->addMenu("Mostrar painéis");
    m_showPlacesAct = panelsMenu->addAction("Locais");
    m_showPlacesAct->setCheckable(true);
    m_showPlacesAct->setChecked(true);
    m_showPlacesAct->setShortcut(QKeySequence(Qt::Key_F9));
    connect(m_showPlacesAct, &QAction::toggled, this, &DolphinWindow::togglePlacesPanel);
    m_showInfoAct = panelsMenu->addAction("Informações");
    m_showInfoAct->setCheckable(true);
    m_showInfoAct->setChecked(false);
    m_showInfoAct->setShortcut(QKeySequence(Qt::Key_F11));
    connect(m_showInfoAct, &QAction::toggled, this, &DolphinWindow::toggleInfoPanel);

    viewMenu->addSeparator();
    QAction *split = viewMenu->addAction(QIcon::fromTheme("view-split-left-right"), "Dividir");
    split->setShortcut(QKeySequence(Qt::Key_F3));
    split->setCheckable(true);
    connect(split, &QAction::triggered, this, &DolphinWindow::toggleSplit);
    QAction *reload = viewMenu->addAction(QIcon::fromTheme("view-refresh"), "Recarregar");
    reload->setShortcut(QKeySequence::Refresh);
    connect(reload, &QAction::triggered, this, &DolphinWindow::doRefresh);

    QMenu *goMenu = menuBar()->addMenu("Ir");
    QAction *back = goMenu->addAction(QIcon::fromTheme("go-previous"), "Voltar");
    back->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Left));
    connect(back, &QAction::triggered, this, &DolphinWindow::goBack);
    QAction *fwd = goMenu->addAction(QIcon::fromTheme("go-next"), "Avançar");
    fwd->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Right));
    connect(fwd, &QAction::triggered, this, &DolphinWindow::goForward);
    QAction *up = goMenu->addAction(QIcon::fromTheme("go-up"), "Acima");
    up->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Up));
    connect(up, &QAction::triggered, this, &DolphinWindow::goUp);
    QAction *home = goMenu->addAction(QIcon::fromTheme("go-home"), "Pasta pessoal");
    home->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Home));
    connect(home, &QAction::triggered, this, &DolphinWindow::goHome);

    QMenu *toolsMenu = menuBar()->addMenu("Ferramentas");
    QAction *filter = toolsMenu->addAction(QIcon::fromTheme("view-filter"), "Filtrar...");
    filter->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_I));
    connect(filter, &QAction::triggered, this, [this](){ m_filterEdit->setFocus(); m_filterEdit->selectAll(); });
    QAction *term = toolsMenu->addAction(QIcon::fromTheme("utilities-terminal"), "Abrir terminal");
    term->setShortcut(QKeySequence(Qt::Key_F4));
    connect(term, &QAction::triggered, this, &DolphinWindow::doOpenTerminal);

    QMenu *settingsMenu = menuBar()->addMenu("Configurações");
    m_showMenuBarAct = settingsMenu->addAction("Mostrar barra de menus");
    m_showMenuBarAct->setCheckable(true);
    m_showMenuBarAct->setChecked(true);
    m_showMenuBarAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_M));
    connect(m_showMenuBarAct, &QAction::toggled, this, &DolphinWindow::toggleMenuBar);
    settingsMenu->addSeparator();
    m_darkModeAct = settingsMenu->addAction("Modo escuro");
    m_darkModeAct->setCheckable(true);
    m_darkModeAct->setChecked(false);
    m_darkModeAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D));
    connect(m_darkModeAct, &QAction::toggled, this, &DolphinWindow::toggleDarkMode);

    QMenu *helpMenu = menuBar()->addMenu("Ajuda");
    QAction *about = helpMenu->addAction(QIcon(bloodAppIcon()), "Sobre o Blood Orca");
    connect(about, &QAction::triggered, this, [this](){
        QMessageBox::about(this, "Blood Orca",
            "Blood Orca\n\n"
            "Gerenciador de arquivos em Rust + Qt6, inspirado no KDE Dolphin.\n"
            "Núcleo/CLI em Blood.\n\n"
            "Sem extensões KDE/KIO.\n"
            "Tema: ícone Dolphin recolorido em vermelho (Blood).");
    });
}

void DolphinWindow::addPlaceSection(const QString &title) {
    QListWidgetItem *it = new QListWidgetItem(title);
    QFont f = it->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 0.92);
    it->setFont(f);
    it->setFlags(Qt::NoItemFlags);
    const QColor c = m_darkMode ? QColor("#d6bfc1") : QColor("#666666");
    it->setForeground(c);
    it->setData(Qt::UserRole, QString());
    it->setSizeHint(QSize(0, 26));
    m_placesList->addItem(it);
}

void DolphinWindow::addPlace(const QString &name, const QString &path, const QString &iconName) {
    QListWidgetItem *it = new QListWidgetItem(QIcon::fromTheme(iconName, QIcon::fromTheme("folder")), name);
    it->setData(Qt::UserRole, path);
    it->setToolTip(path);
    m_placesList->addItem(it);
}

void DolphinWindow::setupPlaces() {
    m_placesList->clear();

    // Atalhos (igual Dolphin): Lixeira fica junto dos locais
    addPlaceSection("Locais");
    const QString home = QDir::homePath();
    addPlace("Início", home, "user-home");
    auto addIfExists = [this](const QString &name, const QString &path, const QString &icon) {
        if (QDir(path).exists()) addPlace(name, path, icon);
    };
    addIfExists("Área de trabalho", home + "/Desktop", "user-desktop");
    addIfExists("Documentos", home + "/Documents", "folder-documents");
    addIfExists("Downloads", home + "/Downloads", "folder-download");
    addIfExists("Músicas", home + "/Music", "folder-music");
    addIfExists("Imagens", home + "/Pictures", "folder-pictures");
    addIfExists("Vídeos", home + "/Videos", "folder-videos");
    addPlace("Lixeira", home + "/.local/share/Trash/files", "user-trash");

    addPlaceSection("Remoto");
    addPlace("Rede", "network:///", "folder-network");

    addPlaceSection("Recentes");
    addPlace("Arquivos recentes", "recent:///", "document-open-recent");
    addPlace("Locais recentes", "recentlocations:///", "folder-recent");

    // Dispositivos montados (separado dos atalhos)
    addPlaceSection("Dispositivos");
    addPlace("Disco do sistema", "/", "drive-harddisk");

    const QList<QStorageInfo> vols = QStorageInfo::mountedVolumes();
    QSet<QString> seen;
    seen.insert(QDir("/").absolutePath());
    for (const QStorageInfo &v : vols) {
        if (!v.isValid() || !v.isReady()) continue;
        const QString root = QDir(v.rootPath()).absolutePath();
        if (root.isEmpty() || seen.contains(root)) continue;

        const QByteArray fsb = v.fileSystemType();
        const QString fs = QString::fromLatin1(fsb).toLower();

        // Ignore pseudo/system mounts
        const bool pseudo = (fs == "tmpfs" || fs == "proc" || fs == "sysfs" || fs == "cgroup" || fs == "cgroup2"
            || fs == "overlay" || fs == "squashfs" || fs == "devtmpfs" || fs == "devpts" || fs == "mqueue"
            || fs == "hugetlbfs" || fs == "pstore" || fs == "efivarfs" || fs == "tracefs" || fs == "securityfs"
            || fs == "autofs" || fs == "ramfs" || fs == "nsfs" || fs == "bpf" || fs == "debugfs"
            || fs.startsWith("fuse.portal") || fs.startsWith("fuse.gvfsd"));
        if (pseudo) continue;

        const bool userMount = root.startsWith("/run/media/") || root.startsWith("/media/") || root.startsWith("/mnt/");
        const bool commonFs = (fs == "ext4" || fs == "ext3" || fs == "ext2" || fs == "btrfs" || fs == "xfs" || fs == "f2fs"
            || fs == "vfat" || fs == "ntfs" || fs == "ntfs3" || fs == "exfat" || fs == "fuseblk" || fs == "udf"
            || fs == "hfsplus" || fs == "apfs");
        if (!userMount && !commonFs) continue;

        // Skip common boot/efi mounts as "device shortcuts" noise unless removable-ish
        if (!userMount && (root == "/boot" || root.startsWith("/boot/") || root == "/home")) continue;

        seen.insert(root);
        QString label = v.displayName().trimmed();
        if (label.isEmpty()) label = v.name().trimmed();
        if (label.isEmpty() || label == root) {
            label = QFileInfo(root).fileName();
        }
        if (label.isEmpty()) label = root;

        const bool removableHint = userMount || fs == "vfat" || fs == "ntfs" || fs == "ntfs3" || fs == "exfat" || fs == "fuseblk" || fs == "udf";
        const QString icon = removableHint ? "drive-removable-media" : "drive-harddisk";
        addPlace(label, root, icon);
    }
}

void DolphinWindow::onPlaceActivated(QListWidgetItem *item) {
    if (!item) return;
    const QString path = item->data(Qt::UserRole).toString();
    if (path.isEmpty()) return;
    if (path == "network:///" || path == "recent:///" || path == "recentlocations:///") {
        statusBar()->showMessage("Local remoto/recente ainda não implementado nesta versão GUI (sem KIO).", 3500);
        return;
    }
    if (QDir(path).exists()) navigateTo(path, true);
    else statusBar()->showMessage("Local não encontrado: " + path, 3000);
}

FilePane& DolphinWindow::activePane() { return m_activePane == 0 ? m_pane1 : m_pane2; }
const FilePane& DolphinWindow::activePane() const { return m_activePane == 0 ? m_pane1 : m_pane2; }

QAbstractItemView* DolphinWindow::activeView() {
    FilePane &p = activePane();
    if (m_viewMode == ViewMode::Details) return p.details;
    return p.icons;
}

void DolphinWindow::setActivePane(int idx) {
    m_activePane = (idx == 1 && m_split) ? 1 : 0;
    m_currentPath = activePane().path;
    m_pathEdit->setText(m_currentPath);
    rebuildBreadcrumb();
    syncNavActions();
    updateStatus();
}

void DolphinWindow::rebuildBreadcrumb() {
    if (!m_breadcrumbLayout) return;
    while (QLayoutItem *child = m_breadcrumbLayout->takeAt(0)) {
        if (child->widget()) child->widget()->deleteLater();
        delete child;
    }

    const QString path = m_currentPath;
    QString accum = "/";
    QFileInfo fi(path);

    auto addCrumb = [this](const QString &label, const QString &target, bool last) {
        QPushButton *btn = new QPushButton(label, m_breadcrumbWidget);
        btn->setFlat(true);
        btn->setCursor(Qt::PointingHandCursor);
        const QString hover = m_darkMode ? "rgba(229,115,115,0.16)" : "rgba(198,40,40,0.10)";
        const QString text = m_darkMode ? "#f3ecec" : "#1e1e1e";
        btn->setStyleSheet(last
            ? QString("QPushButton{padding:4px 6px; font-weight:600; border:0; color:%1; background:transparent;}").arg(text)
            : QString("QPushButton{padding:4px 6px; border:0; color:%1; background:transparent;} QPushButton:hover{background:%2; border-radius:4px;}").arg(text, hover));
        connect(btn, &QPushButton::clicked, this, [this, target](){ navigateTo(target, true); });
        m_breadcrumbLayout->addWidget(btn);
    };
    auto addSep = [this]() {
        QLabel *sep = new QLabel("›", m_breadcrumbWidget);
        sep->setStyleSheet(m_darkMode ? "color: #bfa8aa; padding:0 2px;" : "color: #777; padding:0 2px;");
        m_breadcrumbLayout->addWidget(sep);
    };

    addCrumb("/", "/", path == "/");
    if (path != "/") {
        const QStringList parts = path.split('/', Qt::SkipEmptyParts);
        QString built = "";
        for (int i = 0; i < parts.size(); ++i) {
            built += "/" + parts[i];
            addSep();
            addCrumb(parts[i], built, i == parts.size() - 1);
        }
    }
    m_breadcrumbLayout->addStretch(1);
}

void DolphinWindow::navigateTo(const QString &path, bool pushHistory) {
    QFileInfo fi(path);
    QString p = fi.exists() ? fi.absoluteFilePath() : path;
    if (QFileInfo(p).isFile()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(p));
        return;
    }
    if (!QDir(p).exists()) {
        statusBar()->showMessage("Caminho não encontrado: " + p, 3000);
        return;
    }

    FilePane &pane = activePane();
    if (pushHistory && !pane.path.isEmpty() && pane.path != p) {
        pane.backHistory.append(pane.path);
        pane.forwardHistory.clear();
    }
    pane.path = QDir(p).absolutePath();
    m_currentPath = pane.path;

    // watch dir for changes
    if (m_watcher) {
        const auto dirs = m_watcher->directories();
        if (!dirs.isEmpty()) m_watcher->removePaths(dirs);
        m_watcher->addPath(m_currentPath);
        if (m_split && !m_pane2.path.isEmpty() && QDir(m_pane2.path).exists() && m_pane2.path != m_currentPath)
            m_watcher->addPath(m_pane2.path);
    }

    rebuildPaneModel(pane);

    m_pathEdit->setText(m_currentPath);
    const QString name = QFileInfo(m_currentPath).fileName();
    setWindowTitle((name.isEmpty() ? m_currentPath : name) + " — Blood Orca");
    rebuildBreadcrumb();
    syncNavActions();
    updateStatus();

    // sync places selection
    for (int i = 0; i < m_placesList->count(); ++i) {
        QListWidgetItem *it = m_placesList->item(i);
        if (!it) continue;
        const QString pp = it->data(Qt::UserRole).toString();
        if (!pp.isEmpty() && QDir(pp).absolutePath() == QDir(m_currentPath).absolutePath()) {
            m_placesList->setCurrentItem(it);
            break;
        }
        if (pp == "/" && m_currentPath == "/") { m_placesList->setCurrentItem(it); break; }
    }
}

QString DolphinWindow::selectedPath() const {
    const FilePane &pane = activePane();
    const QAbstractItemView *view = (m_viewMode == ViewMode::Details) ? static_cast<const QAbstractItemView*>(pane.details) : static_cast<const QAbstractItemView*>(pane.icons);
    if (!view || !view->selectionModel()) return QString();
    QModelIndexList indexes = view->selectionModel()->selectedRows();
    if (indexes.isEmpty()) indexes = view->selectionModel()->selectedIndexes();
    for (const QModelIndex &idx : indexes) {
        const QString p = idx.data(FullPathRole).toString();
        if (!p.isEmpty() && !idx.data(IsGroupRole).toBool()) return p;
    }
    return QString();
}

QModelIndex DolphinWindow::mapToSource(const QModelIndex &proxyIndex) const {
    return proxyIndex;
}

void DolphinWindow::goBack() {
    FilePane &pane = activePane();
    if (pane.backHistory.isEmpty()) return;
    QString p = pane.backHistory.takeLast();
    pane.forwardHistory.prepend(pane.path);
    navigateTo(p, false);
}

void DolphinWindow::goForward() {
    FilePane &pane = activePane();
    if (pane.forwardHistory.isEmpty()) return;
    QString p = pane.forwardHistory.takeFirst();
    pane.backHistory.append(pane.path);
    navigateTo(p, false);
}

void DolphinWindow::goUp() {
    QDir d(activePane().path);
    if (d.cdUp()) navigateTo(d.absolutePath(), true);
}

void DolphinWindow::goHome() {
    navigateTo(QDir::homePath(), true);
}

void DolphinWindow::pathEdited() {
    QString p = m_pathEdit->text().trimmed();
    if (p.startsWith("~")) p = QDir::homePath() + p.mid(1);
    QFileInfo fi(p);
    if (fi.exists() && fi.isDir()) {
        navigateTo(fi.absoluteFilePath(), true);
        m_editPathAct->setChecked(false);
        togglePathEditor();
    } else if (fi.exists() && fi.isFile()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absoluteFilePath()));
    } else {
        statusBar()->showMessage("Caminho não encontrado: " + p, 3000);
        m_pathEdit->setText(m_currentPath);
    }
}

void DolphinWindow::togglePathEditor() {
    if (m_editPathAct->isChecked()) {
        m_locationStack->setCurrentIndex(1);
        m_pathEdit->setText(m_currentPath);
        m_pathEdit->setFocus();
        m_pathEdit->selectAll();
    } else {
        m_locationStack->setCurrentIndex(0);
        rebuildBreadcrumb();
    }
}

void DolphinWindow::activateIndex(const QModelIndex &index) {
    if (!index.isValid() || index.data(IsGroupRole).toBool()) return;
    QString path = index.data(FullPathRole).toString();
    if (path.isEmpty()) return;
    QFileInfo fi(path);
    if (fi.isDir()) navigateTo(path, true);
    else QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void DolphinWindow::selectionChanged() {
    // Clear accidental group-row selections.
    QAbstractItemView *view = activeView();
    if (view && view->selectionModel()) {
        const QModelIndexList sel = view->selectionModel()->selectedIndexes();
        for (const QModelIndex &idx : sel) {
            if (idx.isValid() && idx.data(IsGroupRole).toBool()) {
                view->selectionModel()->select(idx, QItemSelectionModel::Deselect | QItemSelectionModel::Rows);
            }
        }
    }
    updateStatus();
    showInfoForSelection();
}

void DolphinWindow::updateStatus() {
    QDir d(m_currentPath);
    QDir::Filters filters = QDir::NoDotAndDotDot | QDir::AllEntries | QDir::System;
    if (m_showHidden) filters |= QDir::Hidden;
    QFileInfoList list = d.entryInfoList(filters);
    // apply same name filter as model
    int folders = 0, files = 0;
    for (const QFileInfo &fi : list) {
        if (!m_nameFilter.isEmpty() && !fi.fileName().contains(m_nameFilter, Qt::CaseInsensitive)) continue;
        if (fi.isDir()) folders++; else files++;
    }
    QString left = QString("  %1 pastas, %2 arquivos").arg(folders).arg(files);

    // selection info
    QAbstractItemView *view = activeView();
    if (view && view->selectionModel()) {
        QModelIndexList indexes = view->selectionModel()->selectedRows();
        if (indexes.isEmpty()) indexes = view->selectionModel()->selectedIndexes();
        QSet<QString> seen;
        qint64 totalSize = 0;
        int count = 0;
        QString first;
        for (const QModelIndex &idx : indexes) {
            if (idx.column() != 0 && !indexes.isEmpty() && view->selectionModel()->selectedRows().size() > 0) {
                // keep rows mode clean
            }
            const QString p = idx.data(FullPathRole).toString();
            if (p.isEmpty() || idx.data(IsGroupRole).toBool() || seen.contains(p)) continue;
            seen.insert(p);
            QFileInfo fi(p);
            if (!fi.exists()) continue;
            count++;
            if (first.isEmpty()) first = fi.fileName();
            if (fi.isFile()) totalSize += fi.size();
        }
        if (count == 1) {
            QFileInfo fi(selectedPath());
            if (fi.exists()) {
                left += QString("     %1").arg(fi.fileName());
                if (fi.isFile()) left += QString(" (%1)").arg(humanSize(fi.size()));
            } else if (!first.isEmpty()) {
                left += QString("     %1").arg(first);
            }
        } else if (count > 1) {
            left += QString("     %1 itens selecionados").arg(count);
            if (totalSize > 0) left += QString(" (%1)").arg(humanSize(totalSize));
        }
    }

    m_statusLeft->setText(left);

    QStorageInfo st(m_currentPath);
    if (st.isValid() && st.isReady()) {
        m_statusRight->setText(QString("Espaço livre: %1  ").arg(humanSize(st.bytesAvailable())));
    } else {
        m_statusRight->setText(QString());
    }
    syncNavActions();
}

void DolphinWindow::syncNavActions() {
    FilePane &pane = activePane();
    m_backAct->setEnabled(!pane.backHistory.isEmpty());
    m_forwardAct->setEnabled(!pane.forwardHistory.isEmpty());
    QDir d(pane.path);
    m_upAct->setEnabled(d.cdUp());
}

void DolphinWindow::toggleHidden(bool on) {
    m_showHidden = on;
    // keep menu checkboxes in sync
    for (QAction *a : menuBar()->actions()) {
        if (a->menu() && a->text() == "Exibir") {
            for (QAction *b : a->menu()->actions()) {
                if (b->text().contains("ocultos")) { b->blockSignals(true); b->setChecked(on); b->blockSignals(false); }
            }
        }
    }
    rebuildAllModels();
    updateStatus();
}

void DolphinWindow::updateViewModeActions() {
    m_iconsAct->setChecked(m_viewMode == ViewMode::Icons);
    m_compactAct->setChecked(m_viewMode == ViewMode::Compact);
    m_detailsAct->setChecked(m_viewMode == ViewMode::Details);
}

void DolphinWindow::setIconsView() {
    m_viewMode = ViewMode::Icons;
    updateViewModeActions();
    for (FilePane *pane : {&m_pane1, &m_pane2}) {
        pane->details->hide();
        pane->icons->setViewMode(QListView::IconMode);
        const int icon = qMax(48, m_zoom);
        pane->icons->setIconSize(QSize(icon, icon));
        // No fixed grid when grouped: delegate provides tile/header sizes and wrapping still works.
        pane->icons->setGridSize(m_groupByDate ? QSize() : QSize(qMax(96, icon + 56), qMax(84, icon + 36)));
        pane->icons->setSpacing(12);
        pane->icons->setUniformItemSizes(false);
        pane->icons->setWordWrap(true);
        pane->icons->show();
    }
}

void DolphinWindow::setDetailsView() {
    m_viewMode = ViewMode::Details;
    updateViewModeActions();
    for (FilePane *pane : {&m_pane1, &m_pane2}) {
        pane->icons->hide();
        pane->details->show();
    }
}

void DolphinWindow::setCompactView() {
    m_viewMode = ViewMode::Compact;
    updateViewModeActions();
    for (FilePane *pane : {&m_pane1, &m_pane2}) {
        pane->details->hide();
        pane->icons->setViewMode(QListView::ListMode);
        const int icon = qMax(16, m_zoom / 3);
        pane->icons->setIconSize(QSize(icon, icon));
        pane->icons->setGridSize(QSize());
        pane->icons->setSpacing(2);
        pane->icons->show();
    }
}

void DolphinWindow::applyFilter(const QString &text) {
    m_nameFilter = text.trimmed();
    rebuildAllModels();
    updateStatus();
}

void DolphinWindow::toggleSplit() {
    m_split = !m_split;
    m_splitAct->setChecked(m_split);
    if (m_split) {
        if (m_pane2.path.isEmpty()) m_pane2.path = m_pane1.path;
        rebuildPaneModel(m_pane2);
        m_pane2.container->show();
        m_viewsSplitter->setSizes({1,1});
    } else {
        m_pane2.container->hide();
        setActivePane(0);
    }
    scheduleRefresh();
}

void DolphinWindow::showContextMenu(const QPoint &pos) {
    QAbstractItemView *view = activeView();
    if (!view) return;
    QModelIndex idx = view->indexAt(pos);
    QMenu menu(this);

    if (idx.isValid() && !idx.data(IsGroupRole).toBool()) {
        QString path = idx.data(FullPathRole).toString();
        QFileInfo fi(path);

        QAction *openAct = menu.addAction(QIcon::fromTheme("document-open"), "Abrir");
        connect(openAct, &QAction::triggered, this, [this,path](){
            QFileInfo fi(path);
            if (fi.isDir()) navigateTo(path, true);
            else QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        });

        QAction *openWith = menu.addAction("Abrir com...");
        connect(openWith, &QAction::triggered, this, [this,path](){
            bool ok=false;
            QString cmd = QInputDialog::getText(this, "Abrir com", "Comando:", QLineEdit::Normal, "xdg-open", &ok);
            if (!ok || cmd.trimmed().isEmpty()) return;
            QProcess::startDetached("sh", {"-c", "exec \"$1\" \"$2\"", "sh", cmd, path});
        });

        menu.addSeparator();
        QAction *cutAct = menu.addAction(QIcon::fromTheme("edit-cut"), "Recortar\tCtrl+X");
        connect(cutAct, &QAction::triggered, this, &DolphinWindow::doCut);
        QAction *copyAct = menu.addAction(QIcon::fromTheme("edit-copy"), "Copiar\tCtrl+C");
        connect(copyAct, &QAction::triggered, this, &DolphinWindow::doCopy);
        QAction *pasteAct = menu.addAction(QIcon::fromTheme("edit-paste"), "Colar\tCtrl+V");
        pasteAct->setEnabled(!m_clipboard.isEmpty());
        connect(pasteAct, &QAction::triggered, this, &DolphinWindow::doPaste);
        menu.addSeparator();
        QAction *renameAct = menu.addAction(QIcon::fromTheme("edit-rename"), "Renomear...\tF2");
        connect(renameAct, &QAction::triggered, this, &DolphinWindow::doRename);
        QAction *trashAct = menu.addAction(QIcon::fromTheme("user-trash"), "Mover para a Lixeira\tDel");
        connect(trashAct, &QAction::triggered, this, &DolphinWindow::doDeleteToTrash);
        menu.addSeparator();
        QAction *props = menu.addAction(QIcon::fromTheme("document-properties"), "Propriedades");
        connect(props, &QAction::triggered, this, [this,path](){
            QFileInfo fi(path);
            QString info;
            info += QString("Nome: %1\n").arg(fi.fileName());
            info += QString("Caminho: %1\n").arg(fi.absoluteFilePath());
            info += QString("Tipo: %1\n").arg(fi.isDir() ? "Pasta" : (fi.isSymLink() ? "Link simbólico" : "Arquivo"));
            if (fi.isFile()) info += QString("Tamanho: %1 (%2 bytes)\n").arg(humanSize(fi.size())).arg(fi.size());
            info += QString("Modificado: %1\n").arg(fi.lastModified().toString("yyyy-MM-dd hh:mm:ss"));
            QFile::Permissions p = fi.permissions();
            QString perm;
            perm += (p & QFileDevice::ReadOwner) ? "r" : "-";
            perm += (p & QFileDevice::WriteOwner) ? "w" : "-";
            perm += (p & QFileDevice::ExeOwner) ? "x" : "-";
            perm += (p & QFileDevice::ReadGroup) ? "r" : "-";
            perm += (p & QFileDevice::WriteGroup) ? "w" : "-";
            perm += (p & QFileDevice::ExeGroup) ? "x" : "-";
            perm += (p & QFileDevice::ReadOther) ? "r" : "-";
            perm += (p & QFileDevice::WriteOther) ? "w" : "-";
            perm += (p & QFileDevice::ExeOther) ? "x" : "-";
            info += QString("Permissões: %1\n").arg(perm);
            if (fi.isSymLink()) info += QString("Destino do link: %1\n").arg(fi.symLinkTarget());
            QMessageBox::information(this, "Propriedades", info);
        });
    } else {
        QAction *newFolder = menu.addAction(QIcon::fromTheme("folder-new"), "Criar pasta...");
        connect(newFolder, &QAction::triggered, this, &DolphinWindow::doNewFolder);
        menu.addSeparator();
        QAction *pasteAct = menu.addAction(QIcon::fromTheme("edit-paste"), "Colar");
        pasteAct->setEnabled(!m_clipboard.isEmpty());
        connect(pasteAct, &QAction::triggered, this, &DolphinWindow::doPaste);
        menu.addSeparator();
        QAction *term = menu.addAction(QIcon::fromTheme("utilities-terminal"), "Abrir terminal aqui");
        connect(term, &QAction::triggered, this, &DolphinWindow::doOpenTerminal);
        menu.addSeparator();
        QMenu *viewMenu = menu.addMenu("Modo de exibição");
        connect(viewMenu->addAction("Ícones"), &QAction::triggered, this, &DolphinWindow::setIconsView);
        connect(viewMenu->addAction("Compacto"), &QAction::triggered, this, &DolphinWindow::setCompactView);
        connect(viewMenu->addAction("Detalhes"), &QAction::triggered, this, &DolphinWindow::setDetailsView);
        menu.addSeparator();
        QAction *props = menu.addAction(QIcon::fromTheme("document-properties"), "Propriedades");
        connect(props, &QAction::triggered, this, [this](){
            QFileInfo fi(m_currentPath);
            QStorageInfo st(m_currentPath);
            QString info;
            info += QString("Pasta: %1\n").arg(fi.absoluteFilePath());
            info += QString("Modificado: %1\n").arg(fi.lastModified().toString("yyyy-MM-dd hh:mm:ss"));
            if (st.isValid()) info += QString("Espaço livre: %1\n").arg(humanSize(st.bytesAvailable()));
            QMessageBox::information(this, "Propriedades", info);
        });
    }

    menu.exec(view->viewport()->mapToGlobal(pos));
}


static bool copyRecursively(const QString &src, const QString &dst) {
    QFileInfo sfi(src);
    if (sfi.isDir()) {
        QDir().mkpath(dst);
        QDir dir(src);
        const auto entries = dir.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden | QDir::System);
        for (const QFileInfo &e : entries) {
            if (!copyRecursively(e.absoluteFilePath(), dst + "/" + e.fileName())) return false;
        }
        return true;
    } else {
        QString target = dst;
        if (QFileInfo::exists(target)) {
            QFileInfo dfi(target);
            QString base = dfi.completeBaseName();
            QString ext = dfi.suffix();
            QString dirp = dfi.absolutePath();
            for (int i=1;i<10000;i++) {
                QString cand = dirp + "/" + base + QString(" (%1)").arg(i) + (ext.isEmpty()?"":"."+ext);
                if (!QFileInfo::exists(cand)) { target = cand; break; }
            }
        }
        return QFile::copy(src, target);
    }
}

static bool removeRecursively(const QString &path) {
    QFileInfo fi(path);
    if (!fi.exists()) return false;
    if (fi.isDir() && !fi.isSymLink()) {
        QDir dir(path);
        const auto entries = dir.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden | QDir::System);
        for (const QFileInfo &e : entries) {
            if (!removeRecursively(e.absoluteFilePath())) return false;
        }
        return dir.rmdir(path);
    }
    return QFile::remove(path);
}

void DolphinWindow::doNewFolder() {
    bool ok = false;
    QString name = QInputDialog::getText(this, "Nova pasta", "Nome da pasta:", QLineEdit::Normal, "Nova pasta", &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    QDir d(m_currentPath);
    if (d.exists(name)) {
        QMessageBox::warning(this, "Nova pasta", "Já existe um item com esse nome.");
        return;
    }
    if (!d.mkdir(name)) {
        QMessageBox::warning(this, "Nova pasta", "Não foi possível criar a pasta.");
    }
    refreshCurrentViews();
}

void DolphinWindow::doRename() {
    QString path = selectedPath();
    if (path.isEmpty()) return;
    QFileInfo fi(path);
    bool ok = false;
    QString name = QInputDialog::getText(this, "Renomear", "Novo nome:", QLineEdit::Normal, fi.fileName(), &ok);
    if (!ok || name.trimmed().isEmpty() || name == fi.fileName()) return;
    QString newPath = fi.absoluteDir().filePath(name);
    if (QFileInfo::exists(newPath)) {
        QMessageBox::warning(this, "Renomear", "Já existe um item com esse nome.");
        return;
    }
    QDir dir;
    if (!dir.rename(path, newPath)) {
        QMessageBox::warning(this, "Renomear", "Não foi possível renomear.");
    }
    refreshCurrentViews();
}

void DolphinWindow::doDeleteToTrash() {
    QStringList paths;
    QAbstractItemView *view = activeView();
    if (!view || !view->selectionModel()) return;
    QModelIndexList indexes = view->selectionModel()->selectedRows();
    if (indexes.isEmpty()) indexes = view->selectionModel()->selectedIndexes();
    QSet<QString> seen;
    for (const QModelIndex &idx : indexes) {
        if (idx.data(IsGroupRole).toBool()) continue;
        QString p = idx.data(FullPathRole).toString();
        if (!p.isEmpty() && !seen.contains(p)) { seen.insert(p); paths.append(p); }
    }
    if (paths.isEmpty()) return;

    QMessageBox box(this);
    box.setWindowTitle("Mover para a Lixeira");
    box.setIcon(QMessageBox::Question);
    box.setText(QString("Mover %1 item(ns) para a Lixeira?").arg(paths.size()));
    box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    box.setDefaultButton(QMessageBox::Yes);
    if (box.exec() != QMessageBox::Yes) return;

    QStringList failed;
    for (const QString &p : paths) {
        QFileInfo fi(p);
        bool ok = false;
        QProcess proc;
        proc.start("gio", {"trash", p});
        if (proc.waitForFinished(5000) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) ok = true;
        if (!ok) {
            QProcess proc2;
            proc2.start("kioclient5", {"move", QUrl::fromLocalFile(p).toString(), "trash:/"});
            if (proc2.waitForFinished(5000) && proc2.exitStatus() == QProcess::NormalExit && proc2.exitCode() == 0) ok = true;
        }
        if (!ok) {
            QProcess proc3;
            proc3.start("kioclient6", {"move", QUrl::fromLocalFile(p).toString(), "trash:/"});
            if (proc3.waitForFinished(5000) && proc3.exitStatus() == QProcess::NormalExit && proc3.exitCode() == 0) ok = true;
        }
        if (!ok) {
            QString trashBase = QDir::homePath() + "/.local/share/Trash";
            QDir().mkpath(trashBase + "/files");
            QDir().mkpath(trashBase + "/info");
            QString baseName = fi.fileName();
            QString destName = baseName;
            for (int i=1; QFileInfo::exists(trashBase+"/files/"+destName) || QFileInfo::exists(trashBase+"/info/"+destName+".trashinfo"); ++i) {
                destName = baseName + QString(".%1").arg(i);
            }
            QString infoPath = trashBase + "/info/" + destName + ".trashinfo";
            QFile info(infoPath);
            if (info.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                info.write("[Trash Info]\n");
                info.write("Path=" + QUrl::toPercentEncoding(fi.absoluteFilePath(), "/") + "\n");
                info.write("DeletionDate=" + QDateTime::currentDateTime().toString("yyyy-MM-ddThh:mm:ss").toUtf8() + "\n");
                info.close();
                ok = QDir().rename(p, trashBase + "/files/" + destName);
                if (!ok) ok = copyRecursively(p, trashBase + "/files/" + destName) && removeRecursively(p);
                if (!ok) QFile::remove(infoPath);
            }
        }
        if (!ok) failed.append(fi.fileName());
    }
    if (!failed.isEmpty()) {
        QMessageBox::warning(this, "Lixeira", "Falha ao mover alguns itens:\n" + failed.join("\n"));
    }
    refreshCurrentViews();
}

void DolphinWindow::doDeletePermanent() {
    QStringList paths;
    QAbstractItemView *view = activeView();
    if (!view || !view->selectionModel()) return;
    QModelIndexList indexes = view->selectionModel()->selectedRows();
    if (indexes.isEmpty()) indexes = view->selectionModel()->selectedIndexes();
    QSet<QString> seen;
    for (const QModelIndex &idx : indexes) {
        if (idx.data(IsGroupRole).toBool()) continue;
        QString p = idx.data(FullPathRole).toString();
        if (!p.isEmpty() && !seen.contains(p)) { seen.insert(p); paths.append(p); }
    }
    if (paths.isEmpty()) return;

    QMessageBox box(this);
    box.setWindowTitle("Excluir permanentemente");
    box.setIcon(QMessageBox::Warning);
    box.setText(QString("Excluir PERMANENTEMENTE %1 item(ns)?\nEsta ação não pode ser desfeita.").arg(paths.size()));
    box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    box.setDefaultButton(QMessageBox::No);
    if (box.exec() != QMessageBox::Yes) return;

    QStringList failed;
    for (const QString &p : paths) {
        if (!removeRecursively(p)) failed.append(QFileInfo(p).fileName());
    }
    if (!failed.isEmpty()) {
        QMessageBox::warning(this, "Excluir", "Falha ao excluir alguns itens:\n" + failed.join("\n"));
    }
    refreshCurrentViews();
}

void DolphinWindow::doCopy() {
    QAbstractItemView *view = activeView();
    if (!view || !view->selectionModel()) return;
    QModelIndexList indexes = view->selectionModel()->selectedRows();
    if (indexes.isEmpty()) indexes = view->selectionModel()->selectedIndexes();
    m_clipboard.clear();
    QSet<QString> seen;
    for (const QModelIndex &idx : indexes) {
        if (idx.data(IsGroupRole).toBool()) continue;
        QString p = idx.data(FullPathRole).toString();
        if (!p.isEmpty() && !seen.contains(p)) { seen.insert(p); m_clipboard.append(p); }
    }
    m_clipboardCut = false;
    if (!m_clipboard.isEmpty()) statusBar()->showMessage(QString("Copiado: %1 item(ns)").arg(m_clipboard.size()), 2000);
}

void DolphinWindow::doCut() {
    doCopy();
    m_clipboardCut = !m_clipboard.isEmpty();
    if (!m_clipboard.isEmpty()) statusBar()->showMessage(QString("Recortar: %1 item(ns)").arg(m_clipboard.size()), 2000);
}

void DolphinWindow::doPaste() {
    if (m_clipboard.isEmpty()) return;
    QString destDir = m_currentPath;
    int okc = 0, failc = 0;
    for (const QString &src : m_clipboard) {
        QFileInfo fi(src);
        if (!fi.exists()) { failc++; continue; }
        QString dest = destDir + "/" + fi.fileName();
        if (QDir(src).absolutePath() == QDir(dest).absolutePath()) { failc++; continue; }

        bool ok = false;
        if (m_clipboardCut) {
            ok = QFile::rename(src, dest);
            if (!ok) {
                ok = copyRecursively(src, dest);
                if (ok) ok = removeRecursively(src);
            }
        } else {
            // avoid overwrite by auto-rename
            if (QFileInfo::exists(dest)) {
                QFileInfo dfi(dest);
                QString base = dfi.completeBaseName(); QString ext = dfi.suffix();
                for (int i=1;i<10000;i++) {
                    QString cand = destDir + "/" + base + QString(" (%1)").arg(i) + (ext.isEmpty()?"":"."+ext);
                    if (!QFileInfo::exists(cand)) { dest = cand; break; }
                }
            }
            ok = copyRecursively(src, dest);
        }
        if (ok) okc++; else failc++;
    }
    if (m_clipboardCut && okc > 0) m_clipboard.clear();
    statusBar()->showMessage(QString("Concluído: %1 ok, %2 falhas").arg(okc).arg(failc), 3000);
    refreshCurrentViews();
}

void DolphinWindow::doOpenTerminal() {
    QStringList terms = {"konsole", "x-terminal-emulator", "gnome-terminal", "xfce4-terminal", "alacritty", "kitty", "xterm"};
    for (const QString &t : terms) {
        QString found = QStandardPaths::findExecutable(t);
        if (!found.isEmpty()) {
            if (t == "gnome-terminal") QProcess::startDetached(found, {"--working-directory=" + m_currentPath});
            else QProcess::startDetached(found, {}, m_currentPath);
            return;
        }
    }
    QMessageBox::warning(this, "Terminal", "Nenhum emulador de terminal encontrado.");
}

void DolphinWindow::doRefresh() {
    refreshCurrentViews();
}

void DolphinWindow::doOpenFile() {
    QString p = selectedPath();
    if (p.isEmpty()) return;
    QFileInfo fi(p);
    if (fi.isDir()) navigateTo(p, true);
    else QDesktopServices::openUrl(QUrl::fromLocalFile(p));
}


void DolphinWindow::applyTheme(bool dark) {
    m_darkMode = dark;
    if (m_darkModeAct) {
        QSignalBlocker b(m_darkModeAct);
        m_darkModeAct->setChecked(dark);
    }

    QPalette pal;
    if (dark) {
        pal.setColor(QPalette::Window, QColor("#1c1415"));
        pal.setColor(QPalette::WindowText, QColor("#f3ecec"));
        pal.setColor(QPalette::Base, QColor("#1a1415"));
        pal.setColor(QPalette::AlternateBase, QColor("#221819"));
        pal.setColor(QPalette::ToolTipBase, QColor("#2a1e1f"));
        pal.setColor(QPalette::ToolTipText, QColor("#f3ecec"));
        pal.setColor(QPalette::Text, QColor("#f3ecec"));
        pal.setColor(QPalette::Button, QColor("#241a1b"));
        pal.setColor(QPalette::ButtonText, QColor("#f3ecec"));
        pal.setColor(QPalette::BrightText, QColor("#ffffff"));
        pal.setColor(QPalette::Link, QColor("#f2a3a8"));
        pal.setColor(QPalette::Highlight, QColor("#8a2f36"));
        pal.setColor(QPalette::HighlightedText, QColor("#ffffff"));
        pal.setColor(QPalette::PlaceholderText, QColor("#c8b0b2"));
        pal.setColor(QPalette::Mid, QColor("#5a3a3d"));
        pal.setColor(QPalette::Dark, QColor("#120d0e"));
        pal.setColor(QPalette::Shadow, QColor("#000000"));
        pal.setColor(QPalette::Light, QColor("#3a2a2c"));
        pal.setColor(QPalette::Disabled, QPalette::Text, QColor("#9f8d8f"));
        pal.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#9f8d8f"));
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#9f8d8f"));
        pal.setColor(QPalette::Disabled, QPalette::PlaceholderText, QColor("#8b7a7c"));
    } else {
        pal = qApp->style() ? qApp->style()->standardPalette() : QPalette();
        pal.setColor(QPalette::Highlight, QColor("#c62828"));
        pal.setColor(QPalette::HighlightedText, QColor("#ffffff"));
        pal.setColor(QPalette::Link, QColor("#b71c1c"));
        pal.setColor(QPalette::Window, QColor("#f7f5f5"));
        pal.setColor(QPalette::Base, QColor("#ffffff"));
        pal.setColor(QPalette::Text, QColor("#1e1e1e"));
        pal.setColor(QPalette::WindowText, QColor("#1e1e1e"));
        pal.setColor(QPalette::ButtonText, QColor("#1e1e1e"));
    }
    qApp->setPalette(pal);
    qApp->setStyleSheet(appStyleSheet(dark));

    setPalette(pal);
    if (menuBar()) menuBar()->setPalette(pal);
    if (statusBar()) statusBar()->setPalette(pal);
    if (m_toolBar) m_toolBar->setPalette(pal);
    if (m_pathEdit) m_pathEdit->setPalette(pal);
    if (m_filterEdit) m_filterEdit->setPalette(pal);
    if (m_placesPanel) m_placesPanel->setPalette(pal);
    if (m_breadcrumbWidget) m_breadcrumbWidget->setPalette(pal);
    if (m_splitter) m_splitter->setPalette(pal);
    if (m_viewsSplitter) m_viewsSplitter->setPalette(pal);
    if (m_statusLeft) m_statusLeft->setPalette(pal);
    if (m_statusRight) m_statusRight->setPalette(pal);
    if (m_zoomSlider) m_zoomSlider->setPalette(pal);

    if (m_placesList) {
        m_placesList->setPalette(pal);
        m_placesList->viewport()->setPalette(pal);
        for (int i = 0; i < m_placesList->count(); ++i) {
            QListWidgetItem *it = m_placesList->item(i);
            if (!it) continue;
            const bool isSection = it->data(Qt::UserRole).toString().isEmpty() && !(it->flags() & Qt::ItemIsSelectable);
            it->setForeground(isSection ? (dark ? QColor("#e0c8ca") : QColor("#666666")) : pal.color(QPalette::Text));
        }
    }
    if (m_infoView) {
        m_infoView->setPalette(pal);
        m_infoView->viewport()->setPalette(pal);
        m_infoView->document()->setDefaultStyleSheet(QString("body,table,p,div,td,span{color:%1;} a{color:%2;}")
            .arg(dark ? "#f3ecec" : "#1e1e1e", dark ? "#f2a3a8" : "#b71c1c"));
    }
    auto polishPane = [&](FilePane &pane) {
        if (pane.details) {
            pane.details->setPalette(pal);
            pane.details->viewport()->setPalette(pal);
            pane.details->viewport()->setAutoFillBackground(true);
            if (pane.details->header()) {
                pane.details->header()->setPalette(pal);
                pane.details->header()->setAutoFillBackground(true);
            }
        }
        if (pane.icons) {
            pane.icons->setPalette(pal);
            pane.icons->viewport()->setPalette(pal);
            pane.icons->viewport()->setAutoFillBackground(true);
        }
        if (pane.container) pane.container->setPalette(pal);
    };
    polishPane(m_pane1);
    polishPane(m_pane2);

    rebuildBreadcrumb();
    showInfoForSelection();
}

void DolphinWindow::toggleDarkMode(bool on) {
    applyTheme(on);
    saveSettings();
}

void DolphinWindow::toggleMenuBar(bool on) {
    menuBar()->setVisible(on);
    if (m_showMenuBarAct) { QSignalBlocker b(m_showMenuBarAct); m_showMenuBarAct->setChecked(on); }
    saveSettings();
}

void DolphinWindow::togglePlacesPanel(bool on) {
    if (m_placesPanel) m_placesPanel->setVisible(on);
    if (m_showPlacesAct) { QSignalBlocker b(m_showPlacesAct); m_showPlacesAct->setChecked(on); }
    saveSettings();
}

void DolphinWindow::toggleInfoPanel(bool on) {
    if (m_infoPanel) m_infoPanel->setVisible(on);
    if (m_showInfoAct) { QSignalBlocker b(m_showInfoAct); m_showInfoAct->setChecked(on); }
    if (on) showInfoForSelection();
    saveSettings();
}

void DolphinWindow::showInfoForSelection() {
    if (!m_infoView || !m_infoPanel || !m_infoPanel->isVisible()) return;

    const QString path = selectedPath();
    QFileInfo fi(path.isEmpty() ? m_currentPath : path);
    const QString muted = m_darkMode ? "#d2bfc1" : "#666666";
    const QString fg = m_darkMode ? "#f3ecec" : "#1e1e1e";
    if (!fi.exists()) {
        m_infoView->setHtml(QString("<span style='color:%1;'>Nada selecionado.</span>").arg(muted));
        return;
    }

    const QString name = fi.fileName().isEmpty() ? fi.absoluteFilePath() : fi.fileName();
    QString html;
    html += QString("<div style='font-size:14px; font-weight:600; margin-bottom:8px; color:%1;'>%2</div>").arg(fg, name.toHtmlEscaped());
    html += QString("<table cellspacing='4' style='color:%1;'>").arg(fg);
    html += QString("<tr><td style='color:%1;'>Tipo:</td><td>%2</td></tr>")
        .arg(muted, QString(fi.isDir() ? "Pasta" : (fi.isSymLink() ? "Link simbólico" : "Arquivo")).toHtmlEscaped());
    if (fi.isFile()) {
        html += QString("<tr><td style='color:%1;'>Tamanho:</td><td>%2</td></tr>").arg(muted, humanSize(fi.size()).toHtmlEscaped());
    }
    html += QString("<tr><td style='color:%1;'>Modificado:</td><td>%2</td></tr>")
        .arg(muted, fi.lastModified().toString("yyyy-MM-dd hh:mm:ss").toHtmlEscaped());
    html += QString("<tr><td style='color:%1;'>Caminho:</td><td style='word-break:break-all;'>%2</td></tr>")
        .arg(muted, fi.absoluteFilePath().toHtmlEscaped());
    if (fi.isSymLink()) {
        html += QString("<tr><td style='color:%1;'>Destino:</td><td style='word-break:break-all;'>%2</td></tr>")
            .arg(muted, fi.symLinkTarget().toHtmlEscaped());
    }
    html += "</table>";

    if (fi.isDir()) {
        QDir d(fi.absoluteFilePath());
        const QFileInfoList kids = d.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::System | QDir::Hidden);
        int folders = 0, files = 0;
        for (const QFileInfo &k : kids) { if (k.isDir()) folders++; else files++; }
        html += QString("<p style='color:%1; margin-top:10px;'>%2 pastas, %3 arquivos</p>").arg(muted).arg(folders).arg(files);
    }

    m_infoView->setHtml(html);
}

void DolphinWindow::applyZoom(int value) {
    m_zoom = qBound(72, value, 160);
    if (m_zoomSlider && m_zoomSlider->value() != m_zoom) {
        QSignalBlocker b(m_zoomSlider);
        m_zoomSlider->setValue(m_zoom);
    }

    const int icon = m_zoom;
    const int gridW = qMax(96, icon + 56);
    const int gridH = qMax(84, icon + 36);

    for (FilePane *pane : {&m_pane1, &m_pane2}) {
        if (!pane->icons) continue;
        pane->icons->setIconSize(QSize(icon, icon));
        if (pane->icons->viewMode() == QListView::IconMode) {
            pane->icons->setGridSize(m_groupByDate ? QSize() : QSize(gridW, gridH));
            pane->icons->setSpacing(12);
        } else {
            pane->icons->setIconSize(QSize(qMax(16, icon / 3), qMax(16, icon / 3)));
            pane->icons->setGridSize(QSize());
            pane->icons->setSpacing(2);
        }
    }
}

void DolphinWindow::updateZoom(int value) {
    applyZoom(value);
    rebuildAllModels();
    saveSettings();
}

void DolphinWindow::updateSortIndicator() {
    if (m_sortNameAct) m_sortNameAct->setChecked(m_sortColumn == 0);
    if (m_sortSizeAct) m_sortSizeAct->setChecked(m_sortColumn == 1);
    if (m_sortTypeAct) m_sortTypeAct->setChecked(m_sortColumn == 2);
    if (m_sortDateAct) m_sortDateAct->setChecked(m_sortColumn == 3);
    if (m_sortDescAct) { QSignalBlocker b(m_sortDescAct); m_sortDescAct->setChecked(m_sortOrder == Qt::DescendingOrder); }
    if (m_sortDirsFirstAct) { QSignalBlocker b(m_sortDirsFirstAct); m_sortDirsFirstAct->setChecked(m_dirsFirst); }
    if (m_groupByDateAct) { QSignalBlocker b(m_groupByDateAct); m_groupByDateAct->setChecked(m_groupByDate); }
}

void DolphinWindow::setSortByName() { m_sortColumn = 0; updateSortIndicator(); rebuildAllModels(); saveSettings(); }
void DolphinWindow::setSortBySize() { m_sortColumn = 1; updateSortIndicator(); rebuildAllModels(); saveSettings(); }
void DolphinWindow::setSortByType() { m_sortColumn = 2; updateSortIndicator(); rebuildAllModels(); saveSettings(); }
void DolphinWindow::setSortByDate() { m_sortColumn = 3; updateSortIndicator(); rebuildAllModels(); saveSettings(); }

void DolphinWindow::toggleSortDescending(bool on) {
    m_sortOrder = on ? Qt::DescendingOrder : Qt::AscendingOrder;
    updateSortIndicator();
    rebuildAllModels();
    saveSettings();
}

void DolphinWindow::toggleSortDirsFirst(bool on) {
    m_dirsFirst = on;
    updateSortIndicator();
    rebuildAllModels();
    saveSettings();
}

void DolphinWindow::toggleGroupByDate(bool on) {
    m_groupByDate = on;
    updateSortIndicator();
    applyZoom(m_zoom);
    rebuildAllModels();
    saveSettings();
}

void DolphinWindow::restoreSettings() {
    QSettings s("BloodOrca", "BloodOrcaGUI");
    m_darkMode = s.value("darkMode", false).toBool();
    m_zoom = s.value("zoom", 96).toInt();
    m_sortColumn = s.value("sortColumn", 0).toInt();
    m_sortOrder = s.value("sortDescending", false).toBool() ? Qt::DescendingOrder : Qt::AscendingOrder;
    m_dirsFirst = s.value("dirsFirst", true).toBool();
    m_groupByDate = s.value("groupByDate", true).toBool();

    const bool showMenu = s.value("showMenuBar", true).toBool();
    const bool showPlaces = s.value("showPlaces", true).toBool();
    const bool showInfo = s.value("showInfo", false).toBool();
    const bool split = s.value("split", false).toBool();
    const bool hidden = s.value("showHidden", false).toBool();
    const QString viewMode = s.value("viewMode", "icons").toString();

    if (m_showMenuBarAct) { QSignalBlocker b(m_showMenuBarAct); m_showMenuBarAct->setChecked(showMenu); menuBar()->setVisible(showMenu); }
    if (m_showPlacesAct) { QSignalBlocker b(m_showPlacesAct); m_showPlacesAct->setChecked(showPlaces); if (m_placesPanel) m_placesPanel->setVisible(showPlaces); }
    if (m_showInfoAct) { QSignalBlocker b(m_showInfoAct); m_showInfoAct->setChecked(showInfo); if (m_infoPanel) m_infoPanel->setVisible(showInfo); }
    if (m_darkModeAct) { QSignalBlocker b(m_darkModeAct); m_darkModeAct->setChecked(m_darkMode); }
    if (m_groupByDateAct) { QSignalBlocker b(m_groupByDateAct); m_groupByDateAct->setChecked(m_groupByDate); }

    if (viewMode == "details") m_viewMode = ViewMode::Details;
    else if (viewMode == "compact") m_viewMode = ViewMode::Compact;
    else m_viewMode = ViewMode::Icons;

    m_showHidden = hidden;
    // apply view mode
    if (m_viewMode == ViewMode::Icons) setIconsView();
    else if (m_viewMode == ViewMode::Compact) setCompactView();
    else setDetailsView();

    if (split) { m_split = false; toggleSplit(); }
}

void DolphinWindow::saveSettings() {
    QSettings s("BloodOrca", "BloodOrcaGUI");
    s.setValue("darkMode", m_darkMode);
    s.setValue("zoom", m_zoom);
    s.setValue("sortColumn", m_sortColumn);
    s.setValue("sortDescending", m_sortOrder == Qt::DescendingOrder);
    s.setValue("dirsFirst", m_dirsFirst);
    s.setValue("groupByDate", m_groupByDate);
    s.setValue("showMenuBar", menuBar()->isVisible());
    s.setValue("showPlaces", m_placesPanel ? m_placesPanel->isVisible() : true);
    s.setValue("showInfo", m_infoPanel ? m_infoPanel->isVisible() : false);
    s.setValue("split", m_split);
    s.setValue("showHidden", m_showHidden);
    QString vm = "icons";
    if (m_viewMode == ViewMode::Details) vm = "details";
    else if (m_viewMode == ViewMode::Compact) vm = "compact";
    s.setValue("viewMode", vm);
}

void DolphinWindow::closeEvent(QCloseEvent *event) {
    saveSettings();
    QMainWindow::closeEvent(event);
}

bool DolphinWindow::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::BackButton || me->button() == Qt::ForwardButton) {
            if (m_pane1.details && (watched == m_pane1.details->viewport() || watched == m_pane1.details || watched == m_pane1.icons->viewport() || watched == m_pane1.icons)) {
                setActivePane(0);
            } else if (m_pane2.details && (watched == m_pane2.details->viewport() || watched == m_pane2.details || watched == m_pane2.icons->viewport() || watched == m_pane2.icons)) {
                setActivePane(1);
            }
            if (me->button() == Qt::BackButton) goBack();
            else goForward();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void DolphinWindow::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::BackButton) { goBack(); event->accept(); return; }
    if (event->button() == Qt::ForwardButton) { goForward(); event->accept(); return; }
    QMainWindow::mousePressEvent(event);
}

extern "C" int db_gui_run(int argc, char** argv, const char* start_path) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Blood Orca");
    QApplication::setOrganizationName("BloodOrca");
    QApplication::setDesktopFileName("blood-orca");
    QApplication::setStyle("Fusion");

    DolphinWindow w(QString::fromUtf8(start_path ? start_path : ""));
    w.show();
    return app.exec();
}
