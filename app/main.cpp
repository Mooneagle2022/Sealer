#include "i18n.h"
#include <QApplication>
#include <QActionGroup>
#include <QAbstractButton>
#include <QSettings>
#include <QLocale>
#include <QLibraryInfo>
#include <QTranslator>
#include <QAction>
#include <QCalendarWidget>
#include <QPainter>
#include <QTextCharFormat>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QMenuBar>
#include <QMenu>
#include <QTextBrowser>
#include <QMimeData>
#include <QUrl>
#include <QUuid>
#include <QToolButton>
#include <QLibrary>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QKeySequence>
#include <QLineEdit>
#include <QListWidget>
#include <QShortcut>
#include <QMessageBox>
#include <QProcess>
#include <QProcessEnvironment>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QTabWidget>
#include <QTimeZone>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <qt_windows.h>

namespace {

const auto unlockTimeFormat = QStringLiteral("yyyy-MM-dd HH:mm");

class UnlockCalendar : public QCalendarWidget
{
public:
    explicit UnlockCalendar(const QDate &today) : today(today) {}

protected:
    void paintCell(QPainter *painter, const QRect &rect, QDate date) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const int side = qMin(rect.width(), rect.height()) - 4;
        QRect marker(0, 0, side, side);
        marker.moveCenter(rect.center());
        const bool selected = date == selectedDate();
        if (selected || date == today) {
            painter->setBrush(selected ? QBrush(QColor("#f7b537")) : Qt::NoBrush);
            painter->setPen(QColor("#f7b537"));
            painter->drawRoundedRect(marker, 8, 8);
        }
        painter->setPen(selected ? QColor("#191b1e") :
                        date.month() == monthShown() ? QColor("#edeef0") : QColor("#959ba4"));
        painter->drawText(rect, Qt::AlignCenter, locale().toString(date.day()));
        painter->restore();
    }

private:
    QDate today;
};

QString sealFilter() { return uiText(QStringLiteral("Sealer 加密包 (*.sealer);;所有文件 (*)")); }

QDateTime parseUnlock(const QString &input, const QTimeZone &zone)
{
    const QString value = input.trimmed();
    static const QRegularExpression compact(QStringLiteral("^([0-9]{8})(?: +([0-9]{2}:[0-9]{2}))?$"));
    static const QRegularExpression dashed(QStringLiteral("^([0-9]{4}-[0-9]{2}-[0-9]{2})(?: +([0-9]{2}:[0-9]{2}))?$"));
    const auto compactMatch = compact.match(value);
    const auto match = compactMatch.hasMatch() ? compactMatch : dashed.match(value);
    if (!match.hasMatch()) {
        return {};
    }
    const auto date = compactMatch.hasMatch() ? QDate::fromString(match.captured(1), QStringLiteral("yyyyMMdd"))
                                             : QDate::fromString(match.captured(1), Qt::ISODate);
    const auto time = match.captured(2).isEmpty() ? QTime(0, 0)
                                                 : QTime::fromString(match.captured(2), QStringLiteral("HH:mm"));
    if (!date.isValid() || !time.isValid()) {
        return {};
    }
    const QDateTime result(date, time, zone);
    if (result.date() != date || result.time() != time) {
        return {};
    }
    return result;
}

QString utcOffsetText(int offsetSeconds)
{
    const int minutes = qAbs(offsetSeconds) / 60;
    return QStringLiteral("UTC%1%2:%3").arg(QLatin1Char(offsetSeconds < 0 ? '-' : '+'))
        .arg(minutes / 60, 2, 10, QLatin1Char('0')).arg(minutes % 60, 2, 10, QLatin1Char('0'));
}

QString zonedTimeText(const QString &label, const QDateTime &at, const QString &format)
{
    const auto id = at.timeZone().id();
    const auto zoneName = id == "Asia/Shanghai" ? uiText(QStringLiteral("北京时间")) : QString::fromUtf8(id);
    return uiText(label).arg(zoneName, utcOffsetText(at.offsetFromUtc()), at.toString(format));
}

QString localUnlockText(const QDateTime &at)
{
    return zonedTimeText(QStringLiteral("计划解锁（%1，%2）：%3"), at, unlockTimeFormat);
}

QString utcTimeText(const QDateTime &at, const QString &format = unlockTimeFormat)
{
    return uiText(QStringLiteral("同一时刻（UTC）：%1")).arg(at.toUTC().toString(format));
}

QString beaconTimeText(const QDateTime &at)
{
    const auto format = QStringLiteral("yyyy-MM-dd HH:mm:ss");
    return zonedTimeText(QStringLiteral("目标信标时间（%1，%2）：%3"), at, format)
        + QLatin1Char('\n') + utcTimeText(at, format);
}

QString errorEventText(const QJsonObject &message, const QDateTime &beaconAt)
{
    const auto beacon = message.value(QStringLiteral("beaconFailure")).toObject();
    if (beacon.isEmpty() || !beaconAt.isValid()) {
        return message.value(QStringLiteral("message")).toString();
    }
    return uiText(QStringLiteral("未获得第 %1 轮信标。")).arg(beacon.value(QStringLiteral("round")).toInteger())
        + QStringLiteral("\n\n") + beaconTimeText(beaconAt) + QStringLiteral("\n\n")
        + uiText(QStringLiteral("信标可能尚未发布，或暂时无法连接信标入口。\n详情：%1"))
            .arg(beacon.value(QStringLiteral("reason")).toString());
}

QWidget *pathRow(QLineEdit *field, const QList<QPushButton *> &buttons)
{
    auto *row = new QWidget;
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(field, 1);
    for (auto *button : buttons) {
        layout->addWidget(button);
    }
    return row;
}

QFormLayout *form(QWidget *page)
{
    auto *layout = new QFormLayout(page);
    layout->setContentsMargins(18, 20, 18, 18);
    layout->setHorizontalSpacing(16);
    layout->setVerticalSpacing(12);
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    return layout;
}

class FramedCheckBox : public QCheckBox
{
public:
    using QCheckBox::QCheckBox;

protected:
    bool hitButton(const QPoint &point) const override { return rect().contains(point); }
};

class SealerWindow : public QWidget
{
public:
    SealerWindow()
    {
        loadSettings();
        setWindowTitle(uiText(QStringLiteral("Sealer  |  本地文件时间封存")));
        setObjectName(QStringLiteral("window"));
        setAcceptDrops(true);
        setMinimumWidth(640);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(20, 12, 20, 14);
        layout->setSpacing(10);
        auto *menuBar = new QMenuBar(this);
        menuBar->setNativeMenuBar(false);
        addSettingsMenu(menuBar);
        auto *helpMenu = menuBar->addMenu(uiText(QStringLiteral("帮助(&H)")));
        const QStringList helpTopics{uiText(QStringLiteral("快速上手")), uiText(QStringLiteral("信标与离线恢复")),
                                     uiText(QStringLiteral("公钥、私钥与备用恢复")), uiText(QStringLiteral("常见问题"))};
        for (int i = 0; i < helpTopics.size(); ++i) {
            auto *action = helpMenu->addAction(helpTopics.at(i));
            if (i == 0) {
                action->setShortcut(QKeySequence(Qt::Key_F1));
            }
            connect(action, &QAction::triggered, this, [this, i] { showHelp(i); });
        }
        layout->setMenuBar(menuBar);
        tabs->addTab(sealPage(), uiText(QStringLiteral("封存")));
        tabs->addTab(restorePage(), uiText(QStringLiteral("恢复")));
        layout->addWidget(tabs, 1);

        status->setObjectName(QStringLiteral("status"));
        status->setWordWrap(true);
        status->setTextFormat(Qt::PlainText);
        status->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(status);
        progress->setRange(0, 0);
        progress->setTextVisible(false);
        progress->setFixedHeight(5);
        progress->hide();
        layout->addWidget(progress);
        resize(800, 490);
        for (auto *field : findChildren<QLineEdit *>()) {
            field->setAcceptDrops(false);
        }
        // Use a dark native caption on Windows versions that support it.
        QLibrary dwm(QStringLiteral("dwmapi"));
        using SetAttribute = HRESULT (WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
        if (const auto setAttribute = reinterpret_cast<SetAttribute>(dwm.resolve("DwmSetWindowAttribute"))) {
            const BOOL dark = TRUE;
            setAttribute(reinterpret_cast<HWND>(winId()), 20, &dark, sizeof(dark));
        }

        setStyleSheet(QString::fromUtf8(R"STYLE(
            QWidget { font-family: "Microsoft YaHei UI", "Segoe UI"; font-size: 10pt; color: #edeef0; }
            QWidget#window, QTabWidget::pane { background: #191b1e; }
            QTabWidget::pane { border: 0; border-top: 1px solid #404248; }
            QTabBar::tab { color: #afb0b4; padding: 9px 24px; border-bottom: 3px solid transparent; }
            QTabBar::tab:selected { color: #ffffff; border-color: #f7b537; }
            QLabel#utcTimePreview, QLabel#status { color: #b7bbc1; }
            QLabel#status { padding: 8px 0 0 0; border-top: 1px solid #404248; }
            QLineEdit, QComboBox, QPushButton { background: #282a2e; border: 1px solid #5a5e65;
                border-radius: 4px; min-height: 32px; padding: 0 10px; }
            QLineEdit { background: #202226; font-family: "Consolas", "Microsoft YaHei UI"; }
            QLineEdit#unlock { color: #ffc45b; }
            QLineEdit:focus, QComboBox:focus, QPushButton:focus, QToolButton:focus { border: 1px solid #ffc45b; }
            QCheckBox#useRecovery, QCheckBox#removeSource {
                background: #232529; border: 1px solid #5a5e65; border-radius: 4px;
                min-height: 32px; padding: 0 10px; spacing: 8px;
            }
            QCheckBox#useRecovery::indicator, QCheckBox#removeSource::indicator { width: 18px; height: 18px; }
            QCheckBox#useRecovery:hover, QCheckBox#removeSource:hover { background: #303338; }
            QCheckBox#useRecovery:checked, QCheckBox#removeSource:checked { background: #392f20; color: #ffc45b; }
            QCheckBox#useRecovery:focus, QCheckBox#removeSource:focus { border-color: #ffc45b; }
            QLineEdit#recoveryRecipient:disabled { background: #1b1d20; border-color: #393c42; color: #92969c; }
            QPushButton:hover { background: #35383d; }
            QPushButton#primary { color: #18191b; background: #f7b537; border-color: #f7b537;
                font-weight: bold; min-width: 110px; min-height: 38px; }
            QPushButton#primary:hover { background: #ffca62; }
            QPushButton:disabled, QPushButton#primary:disabled { color: #a7aaae; background: #35373a; border-color: #45474a; }
            QToolButton { background: transparent; border: 1px solid transparent; padding: 4px; }
            QToolButton:hover { background: #303237; }
            QMenuBar, QMenu { background: #202226; }
            QMenuBar::item { padding: 5px 12px; }
            QMenu::item { padding: 7px 24px; }
            QMenuBar::item:selected, QMenu::item:selected { background: #35383d; }
            QTextBrowser { background: #202226; border: 0; padding: 12px; }
            QProgressBar { background: #36383c; border: none; }
            QProgressBar::chunk { background: #f7b537; }
        )STYLE"));

        applyLanguage(settings.value(QStringLiteral("language"), QStringLiteral("zh_CN")).toString() == QStringLiteral("en"));

        process.setProgram(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("sealer-core.exe")));
        process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
            args->flags |= CREATE_NO_WINDOW;
        });
        connect(&process, &QProcess::readyReadStandardOutput, this, [this] { readEvents(); });
        connect(&process, &QProcess::readyReadStandardError, this, [this] { process.readAllStandardError(); });
        connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                finish(uiText(QStringLiteral("无法启动加密核心，请确认 sealer-core.exe 与 Sealer.exe 位于同一目录。")));
            }
        });
        connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exitStatus) {
            readEvents();
            if (code != 0 || exitStatus != QProcess::NormalExit) {
                finish(failure.isEmpty() ? uiText(QStringLiteral("加密核心异常退出。")) : failure);
            } else if (!completed) {
                finish(uiText(QStringLiteral("加密核心没有返回完成状态。")));
            } else {
                finish({});
            }
        });
    }

protected:
    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (canDrop(event)) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
        }
    }

    void dropEvent(QDropEvent *event) override
    {
        if (!canDrop(event)) {
            event->ignore();
            return;
        }
        const QFileInfo item(event->mimeData()->urls().first().toLocalFile());
        const bool isPackage = item.isFile() && item.suffix().compare(QStringLiteral("sealer"), Qt::CaseInsensitive) == 0;
        tabs->setCurrentIndex(isPackage ? 1 : 0);
        if (isPackage) {
            setPackage(item.absoluteFilePath());
        } else {
            setInput(item.absoluteFilePath());
        }
        status->setText(isPackage ? uiText(QStringLiteral("已选择加密包，请确认恢复目录。"))
                                  : uiText(QStringLiteral("已选择原件，请确认解锁时间。")));
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }

    void closeEvent(QCloseEvent *event) override
    {
        if (process.state() != QProcess::NotRunning) {
            event->ignore();
            return;
        }
        QWidget::closeEvent(event);
    }

private:
    void loadSettings()
    {
        const QTimeZone saved(settings.value(QStringLiteral("timeZone"), QStringLiteral("Asia/Shanghai")).toByteArray());
        if (saved.isValid())
            selectedZone = saved;
    }

    void addSettingsMenu(QMenuBar *bar)
    {
        settingsMenu = bar->addMenu(uiText(QStringLiteral("设置(&S)")));
        auto *languageMenu = settingsMenu->addMenu(uiText(QStringLiteral("语言")));
        auto *group = new QActionGroup(this);
        chineseAction = languageMenu->addAction(QStringLiteral("简体中文"));
        englishAction = languageMenu->addAction(QStringLiteral("English"));
        for (auto *action : {chineseAction, englishAction}) {
            action->setCheckable(true);
            group->addAction(action);
        }
        connect(chineseAction, &QAction::triggered, this, [this] { applyLanguage(false); });
        connect(englishAction, &QAction::triggered, this, [this] { applyLanguage(true); });
        auto *zone = settingsMenu->addAction(uiText(QStringLiteral("时区…")));
        connect(zone, &QAction::triggered, this, [this] { showTimeZoneSettings(); });
    }

    void applyLanguage(bool useEnglish)
    {
        english = useEnglish;
        qApp->removeTranslator(&qtTranslator);
        if (!english) {
            const auto bundled = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("translations"));
            if (qtTranslator.load(QStringLiteral("qtbase_zh_CN"), bundled)
                || qtTranslator.load(QStringLiteral("qtbase_zh_CN"), QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
                qApp->installTranslator(&qtTranslator);
        }
        QLocale::setDefault(QLocale(english ? QLocale::English : QLocale::Chinese));
        settings.setValue(QStringLiteral("language"), english ? QStringLiteral("en") : QStringLiteral("zh_CN"));
        chineseAction->setChecked(!english);
        englishAction->setChecked(english);
        if (helpDialog) {
            delete helpDialog;
            helpDialog = nullptr;
            helpTabs = nullptr;
        }
        // Translate presentation properties only; never alter file paths or user input.
        auto objects = findChildren<QObject *>();
        objects.prepend(this);
        for (auto *object : objects) {
            const auto translateProperty = [object](const char *name) {
                const auto value = object->property(name);
                if (value.isValid())
                    object->setProperty(name, translatedText(value.toString()));
            };
            translateProperty("windowTitle");
            translateProperty("toolTip");
            translateProperty("accessibleName");
            if (qobject_cast<QLabel *>(object) || qobject_cast<QAbstractButton *>(object)
                || qobject_cast<QAction *>(object))
                translateProperty("text");
            if (qobject_cast<QLineEdit *>(object))
                translateProperty("placeholderText");
            if (auto *combo = qobject_cast<QComboBox *>(object))
                for (int i = 0; i < combo->count(); ++i)
                    combo->setItemText(i, translatedText(combo->itemText(i)));
            if (auto *tab = qobject_cast<QTabWidget *>(object))
                for (int i = 0; i < tab->count(); ++i)
                    tab->setTabText(i, translatedText(tab->tabText(i)));
        }
        status->setText(uiText(QStringLiteral("就绪")));
        updateTimePreview();
    }

    void showTimeZoneSettings()
    {
        QDialog dialog(this);
        dialog.setWindowTitle(uiText(QStringLiteral("选择时区")));
        dialog.resize(540, 480);
        auto *layout = new QVBoxLayout(&dialog);
        auto *search = new QLineEdit;
        search->setClearButtonEnabled(true);
        search->setPlaceholderText(english ? QStringLiteral("Search city, time zone or UTC offset")
                                           : QStringLiteral("搜索城市、时区名称或 UTC 偏移"));
        layout->addWidget(search);
        auto *zones = new QListWidget;
        zones->setObjectName(QStringLiteral("timeZoneSelector"));
        layout->addWidget(zones, 1);
        const QMap<QByteArray, QString> cities{
            {"Asia/Shanghai", QStringLiteral("北京 / 上海")}, {"Asia/Hong_Kong", QStringLiteral("香港")},
            {"Asia/Taipei", QStringLiteral("台北")}, {"Asia/Tokyo", QStringLiteral("东京")},
            {"Asia/Seoul", QStringLiteral("首尔")}, {"Asia/Singapore", QStringLiteral("新加坡")},
            {"Asia/Kolkata", QStringLiteral("加尔各答")}, {"Europe/London", QStringLiteral("伦敦")},
            {"Europe/Paris", QStringLiteral("巴黎")}, {"Europe/Berlin", QStringLiteral("柏林")},
            {"America/New_York", QStringLiteral("纽约")}, {"America/Chicago", QStringLiteral("芝加哥")},
            {"America/Los_Angeles", QStringLiteral("洛杉矶")}, {"Australia/Sydney", QStringLiteral("悉尼")}
        };
        const auto now = QDateTime::currentDateTimeUtc();
        auto ids = QTimeZone::availableTimeZoneIds();
        ids.removeAll(selectedZone.id());
        ids.prepend(selectedZone.id());
        for (const auto &id : ids) {
            const QString offset = utcOffsetText(QTimeZone(id).offsetFromUtc(now));
            const QString name = QString::fromUtf8(id);
            QString city = english ? QString() : cities.value(id);
            if (english && id == "Asia/Shanghai")
                city = QStringLiteral("Beijing");
            auto *item = new QListWidgetItem((city.isEmpty() ? QString() : city + QStringLiteral("   "))
                                              + name + QStringLiteral("   ·   ") + offset, zones);
            item->setSizeHint(QSize(0, 32));
            item->setData(Qt::UserRole, id);
            QString keys = name + " " + cities.value(id) + " " + offset;
            if (id == "Asia/Shanghai")
                keys += QStringLiteral(" Beijing 北京时间");
            item->setData(Qt::UserRole + 1, keys.replace('_', ' '));
        }
        zones->setCurrentRow(0);
        auto *empty = new QLabel(english ? QStringLiteral("No matching time zones") : QStringLiteral("没有匹配的时区"));
        empty->setAlignment(Qt::AlignCenter);
        layout->addWidget(empty, 1);
        empty->hide();
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        auto *ok = buttons->button(QDialogButtonBox::Ok);
        ok->setText(uiText(QStringLiteral("确定")));
        ok->setDefault(true);
        buttons->button(QDialogButtonBox::Cancel)->setText(uiText(QStringLiteral("取消")));
        layout->addWidget(buttons);
        connect(search, &QLineEdit::textChanged, &dialog, [=](QString query) {
            query = query.trimmed().replace('_', ' ');
            QListWidgetItem *first = nullptr;
            auto *previous = zones->currentItem();
            for (int i = 0; i < zones->count(); ++i) {
                auto *item = zones->item(i);
                const bool match = item->data(Qt::UserRole + 1).toString().contains(query, Qt::CaseInsensitive);
                item->setHidden(!match);
                if (match && !first)
                    first = item;
            }
            zones->setCurrentItem(previous && !previous->isHidden() ? previous : first);
            zones->setVisible(first != nullptr);
            empty->setVisible(!first);
            ok->setEnabled(first != nullptr);
        });
        auto *down = new QShortcut(QKeySequence(Qt::Key_Down), search);
        down->setContext(Qt::WidgetShortcut);
        connect(down, &QShortcut::activated, zones, [zones] { zones->setFocus(); });
        connect(zones, &QListWidget::itemActivated, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        search->setFocus();
        if (dialog.exec() != QDialog::Accepted || !zones->currentItem())
            return;
        const QTimeZone zone(zones->currentItem()->data(Qt::UserRole).toByteArray());
        if (!zone.isValid() || zone == selectedZone)
            return;
        selectedZone = zone;
        settings.setValue(QStringLiteral("timeZone"), selectedZone.id());
        updateTimePreview();
        clearStaleRecipient();
    }

    void pickUnlockDate()
    {
        const auto at = parseUnlock(unlock->text(), selectedZone);
        const auto today = QDateTime::currentDateTimeUtc().toTimeZone(selectedZone).date();
        QDialog dialog(this);
        dialog.setWindowTitle(uiText(QStringLiteral("选择解锁日期")));
        auto *layout = new QVBoxLayout(&dialog);
        layout->setContentsMargins(18, 18, 18, 16);
        layout->setSpacing(16);
        auto *calendar = new UnlockCalendar(today);
        calendar->setLocale(QLocale(english ? QStringLiteral("en_US") : QStringLiteral("zh_CN")));
        calendar->setMinimumSize(350, 300);
        calendar->setStyleSheet(QStringLiteral(R"(
            QWidget#qt_calendar_navigationbar { background: #292c31; }
            QToolButton { color: #edeef0; font-weight: bold; min-height: 28px;
                padding: 3px 8px; border-radius: 5px; }
            QToolButton:hover { background: #41454c; }
            QAbstractItemView { background: #202226; alternate-background-color: #202226;
                border: 0; padding: 5px; }
        )"));
        QTextCharFormat weekday;
        weekday.setForeground(QColor("#b7bbc1"));
        weekday.setBackground(QColor("#202226"));
        calendar->setHeaderTextFormat(weekday);
        calendar->setWeekdayTextFormat(Qt::Saturday, weekday);
        calendar->setWeekdayTextFormat(Qt::Sunday, weekday);
        calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
        calendar->setSelectedDate(at.isValid() ? at.date() : today);
        layout->addWidget(calendar);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        auto *ok = buttons->button(QDialogButtonBox::Ok);
        ok->setText(uiText(QStringLiteral("确定")));
        ok->setObjectName(QStringLiteral("primary"));
        buttons->button(QDialogButtonBox::Cancel)->setText(uiText(QStringLiteral("取消")));
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(calendar, &QCalendarWidget::activated, &dialog, &QDialog::accept);
        calendar->setFocus();
        if (dialog.exec() == QDialog::Accepted) {
            const auto time = at.isValid() ? at.time() : QTime(0, 0);
            unlock->setText(calendar->selectedDate().toString(Qt::ISODate)
                            + QLatin1Char(' ') + time.toString(QStringLiteral("HH:mm")));
        }
    }

    void pickUnlockTime()
    {
        const auto inputText = unlock->text().trimmed();
        const auto at = parseUnlock(inputText, selectedZone);
        const auto dateText = inputText.section(QLatin1Char(' '), 0, 0);
        auto date = QDate::fromString(dateText, dateText.contains(QLatin1Char('-'))
                                      ? QStringLiteral("yyyy-MM-dd") : QStringLiteral("yyyyMMdd"));
        if (!date.isValid())
            date = QDateTime::currentDateTimeUtc().toTimeZone(selectedZone).date();
        const auto initial = at.isValid() ? at.time() : QTime(0, 0);

        QDialog dialog(this);
        dialog.setWindowTitle(uiText(QStringLiteral("选择解锁时间")));
        dialog.resize(320, 350);
        auto *layout = new QVBoxLayout(&dialog);
        layout->setContentsMargins(18, 18, 18, 16);
        layout->setSpacing(12);
        layout->addWidget(new QLabel(date.toString(Qt::ISODate) + QStringLiteral("   ·   ")
                                     + QString::fromUtf8(selectedZone.id())));
        auto *columns = new QHBoxLayout;
        layout->addLayout(columns);
        auto addColumn = [&](const QString &label, int count, int current) {
            auto *column = new QVBoxLayout;
            columns->addLayout(column);
            column->addWidget(new QLabel(label));
            auto *list = new QListWidget;
            list->setAccessibleName(label);
            list->setMinimumSize(110, 200);
            list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
            for (int i = 0; i < count; ++i) {
                auto *item = new QListWidgetItem(QString::number(i).rightJustified(2, '0'), list);
                item->setTextAlignment(Qt::AlignCenter);
            }
            column->addWidget(list);
            list->setCurrentRow(current);
            list->scrollToItem(list->currentItem(), QAbstractItemView::PositionAtCenter);
            return list;
        };
        auto *hours = addColumn(uiText(QStringLiteral("小时")), 24, initial.hour());
        auto *minutes = addColumn(uiText(QStringLiteral("分钟")), 60, initial.minute());
        dialog.setStyleSheet(QStringLiteral(R"(
            QListWidget { background: #202226; border: 1px solid #45484e; border-radius: 5px; padding: 3px; }
            QListWidget:focus { border-color: #ffc45b; }
            QListWidget::item { padding: 5px; border-radius: 4px; }
            QListWidget::item:hover:!selected { background: #35383d; }
            QListWidget::item:selected { background: #f7b537; color: #191b1e; font-weight: bold; }
        )"));
        auto *warning = new QLabel(uiText(QStringLiteral("该时间在所选时区不存在")));
        layout->addWidget(warning);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        auto *ok = buttons->button(QDialogButtonBox::Ok);
        ok->setObjectName(QStringLiteral("primary"));
        ok->setText(uiText(QStringLiteral("确定")));
        buttons->button(QDialogButtonBox::Cancel)->setText(uiText(QStringLiteral("取消")));
        layout->addWidget(buttons);
        const auto selectedText = [&] {
            return date.toString(Qt::ISODate) + QLatin1Char(' ')
                + QTime(hours->currentRow(), minutes->currentRow()).toString(QStringLiteral("HH:mm"));
        };
        const auto validate = [&] {
            const bool valid = parseUnlock(selectedText(), selectedZone).isValid();
            ok->setEnabled(valid);
            warning->setVisible(!valid);
        };
        connect(hours, &QListWidget::currentRowChanged, &dialog, validate);
        connect(minutes, &QListWidget::currentRowChanged, &dialog, validate);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        validate();
        hours->setFocus();
        if (dialog.exec() == QDialog::Accepted)
            unlock->setText(selectedText());
    }

    void showHelp(int topic)
    {
        if (!helpDialog) {
            helpDialog = new QDialog(this);
            helpDialog->setWindowTitle(uiText(QStringLiteral("Sealer 使用帮助")));
            helpDialog->resize(760, 590);
            auto *layout = new QVBoxLayout(helpDialog);
            helpTabs = new QTabWidget;
            layout->addWidget(helpTabs);
            const auto addTopic = [this](const QString &title, const QString &body) {
                auto *text = new QTextBrowser;
                text->setOpenExternalLinks(false);
                text->document()->setDefaultStyleSheet(QStringLiteral(
                    "body { line-height: 1.5; } h2 { color: #ffc45b; } "
                    "h3 { margin-top: 18px; } p { margin-bottom: 12px; }"));
                text->setHtml(english ? englishHelp(helpTabs->count()) : body);
                helpTabs->addTab(text, title);
            };
            addTopic(uiText(QStringLiteral("快速上手")), QStringLiteral(R"HELP(
                <h2>把文件放进一个到点才能打开的保险箱</h2>
                <p>Sealer 将文件或文件夹加密成一个 <b>.sealer 加密包</b>。恢复时，程序从加密包里取出原来的文件。</p>
                <h3>第一次使用，怎么选？</h3>
                <ol><li>在“封存”页选择原件，确认加密包保存位置。</li>
                <li>填写未来的解锁时间。“2026-12-03 14:30”表示设置中所选时区的下午 2:30；只填日期表示当天凌晨 00:00。默认北京时间（UTC+08:00），可在“设置 → 时区”中修改。</li>
                <li>没有自行安排托管方，就保持“备用恢复”未勾选。</li>
                <li>点击“开始封存”，妥善保存生成的 .sealer 加密包。</li>
                <li>到期后，在“恢复”页选择加密包和恢复目录，保持“在线获取 Quicknet 信标”，点击“开始恢复”。</li></ol>
                <p>建议保留“保存公开信标”的勾选。恢复成功后，信标会保存在恢复目录，文件名为“加密包文件名.beacon.json”，方便以后离线恢复。</p>
                <h3>封存前需要知道</h3>
                <p><b>到期后，任何持有加密包的人都能恢复文件。</b>时间锁不验证打开者的身份。文件和加密包都在本机处理，无需上传。</p>
                <p>勾选“封存成功后删除原件”会在加密包保存并校验后删除原件。普通删除可能留下磁盘残留或其他备份。</p>
                <p>如果删除唯一原件，而目标信标将来一直没有发布，又没有设置备用恢复，就无法恢复文件。长期保存的重要文件应事先考虑备用托管。</p>
            )HELP"));
            addTopic(uiText(QStringLiteral("信标与离线恢复")), QStringLiteral(R"HELP(
                <h2>信标：到指定时间公布的开锁材料</h2>
                <p>这里的“信标”不是定位信号。Quicknet 是一个定时公布公开数据的网络，Sealer 使用其中的数据来解锁文件。</p>
                <p>Quicknet 每 3 秒公布一轮信标，可以把“轮次”理解为编号。封存时，程序选中不早于你所填时间的那一轮；恢复时，必须取得对应轮次的信标。</p>
                <h3>“在线获取 Quicknet 信标”</h3>
                <p>到期后，程序联网下载所需信标，验证它是真的，再在本机恢复文件。这是一般情况下的选择。</p>
                <h3>“使用已保存的信标”</h3>
                <p>就是使用以前下载并保存的开锁材料。选择此方式后，浏览打开对应的 <b>.beacon.json</b> 文件，即可离线恢复。</p>
                <p><b>加密包和对应信标都要保留。</b>信标不含原文件，不能代替加密包；随便找一份信标也不能打开所有包。只有使用同一轮信标的包才能共用它。</p>
                <h3>信标要保密吗？可以提前保存吗？</h3>
                <p>信标是公开数据，不需要保密。目标轮次的信标要等网络发布后才能取得，无法在封存时提前备好。修改电脑日期也不会生成未来的信标。</p>
                <p>保存信标能解决“已经取得信标，以后没网”的问题；如果那轮信标从未发布，保存选项也无能为力。</p>
            )HELP"));
            addTopic(uiText(QStringLiteral("公钥与备用恢复")), QStringLiteral(R"HELP(
                <h2>备用恢复：另请可信任的人保管一把钥匙</h2>
                <p>“独立托管方”是你自己安排的可信任的人或机构。Sealer 不提供托管、定时发布私钥或续约服务，也不会自动替你找托管方。</p>
                <h3>公钥和私钥分别是什么？</h3>
                <p><b>公钥</b>通常以 <b>age1…</b> 开头。可以把它理解为给加密包增加备用开锁方式的材料，可以交给别人，但它本身不能解密。</p>
                <p><b>私钥</b>是真正能打开备用通道的钥匙，需要保密保存。拿到对应私钥和加密包的人，就能恢复文件。</p>
                <h3>具体怎样配合？</h3>
                <ol><li>封存前，与托管方约定私钥的发布时间。</li>
                <li>托管方在自己的电脑上生成密钥，保管私钥，只把公钥交给你。</li>
                <li>你在“封存”页勾选“备用恢复”，在右侧填入公钥，再开始封存。</li>
                <li>托管方到期后交出私钥文件。你在“恢复”页选择“使用托管方发布的恢复私钥”，打开该文件，即可离线恢复。</li></ol>
                <p>供托管方生成密钥的命令（请将输出路径改为自己的安全保存位置）：</p>
                <pre>sealer-core.exe keygen --output D:\Custody\release.agekey</pre>
                <h3>这条备用通道有什么代价？</h3>
                <p>即使 Quicknet 没有发布所需信标，也能使用备用私钥恢复。两种方式任选一种即可，不需要同时拿到信标和私钥。</p>
                <p><b>私钥持有者只要拿到加密包，就能提前解密。</b>时间限制靠托管方遵守约定。如果你自己保留私钥，你也能提前打开。</p>
                <p>不同发布时间应使用不同密钥。同一私钥一旦公开，所有使用对应公钥封存的包都能被打开。备用公钥必须在封存时填写，已有的包不能通过补填获得这条通道。</p>
            )HELP"));
            addTopic(uiText(QStringLiteral("常见问题")), QStringLiteral(R"HELP(
                <h2>遇到问题时怎么判断？</h2>
                <h3>到时间了，为什么还打不开？</h3>
                <p>确认界面显示的目标信标时间已经到达。在线恢复需要能连接信标入口；连接失败不代表文件已损坏。可以稍后重试，或使用以前保存的对应信标。</p>
                <p>如果目标信标始终没有发布，只有封存时设置过的备用私钥能提供另一条恢复途径。软件无法凭空补出信标或私钥。</p>
                <h3>“使用已保存的信标”应该选哪个文件？</h3>
                <p>选择以前在线恢复此包时保存的 .beacon.json 文件。不要选 .sealer 包或托管私钥；程序会检查信标的网络、轮次和签名是否匹配。</p>
                <h3>没有托管方，公钥栏要填什么？</h3>
                <p>保持“备用恢复”未勾选即可，正常到期恢复通过 Quicknet 完成。不要填写密码、随意抄来的公钥或私钥。</p>
                <h3>忘记密码怎么办？</h3>
                <p>Sealer 当前没有设置个人解锁密码。正常恢复依靠对应信标；备用恢复依靠封存时指定公钥所对应的私钥。</p>
                <h3>改电脑时间能提前打开吗？</h3>
                <p>不能。解锁需要实际发布的那轮信标，电脑显示的日期不能代替它。持有备用私钥的人则可以提前解密。</p>
                <h3>恢复会覆盖同名文件吗？</h3>
                <p>不会。遇到目标目录内已有同名文件或文件夹时，请换一个空目录恢复。</p>
                <h3>加密包丢了，只剩信标或私钥能恢复吗？</h3>
                <p>不能。信标和私钥只是开锁材料，原文件内容保存在 .sealer 加密包里。请妥善备份加密包。</p>
            )HELP"));
            auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
            buttons->button(QDialogButtonBox::Close)->setText(uiText(QStringLiteral("关闭")));
            connect(buttons, &QDialogButtonBox::rejected, helpDialog, &QDialog::reject);
            layout->addWidget(buttons);
        }
        helpTabs->setCurrentIndex(topic);
        helpDialog->show();
        helpDialog->raise();
        helpDialog->activateWindow();
    }

    bool canDrop(const QDropEvent *event) const
    {
        const auto urls = event->mimeData()->urls();
        if (!tabs->isEnabled() || !(event->possibleActions() & Qt::CopyAction)
            || urls.size() != 1 || !urls.first().isLocalFile()) {
            return false;
        }
        const QFileInfo item(urls.first().toLocalFile());
        return item.isFile() || item.isDir();
    }

    QWidget *sealPage()
    {
        auto *page = new QWidget;
        auto *layout = form(page);
        auto *file = new QPushButton(uiText(QStringLiteral("文件")));
        auto *folder = new QPushButton(uiText(QStringLiteral("文件夹")));
        auto *save = new QPushButton(uiText(QStringLiteral("浏览")));
        auto *pickDate = new QPushButton(uiText(QStringLiteral("日历")));
        pickDate->setObjectName(QStringLiteral("pickDate"));
        connect(pickDate, &QPushButton::clicked, this, [this] { pickUnlockDate(); });
        auto *pickTime = new QPushButton(uiText(QStringLiteral("时钟")));
        pickTime->setObjectName(QStringLiteral("pickTime"));
        connect(pickTime, &QPushButton::clicked, this, [this] { pickUnlockTime(); });
        auto *seal = new QPushButton(uiText(QStringLiteral("开始封存")));
        seal->setObjectName(QStringLiteral("primary"));
        unlock->setPlaceholderText(uiText(QStringLiteral("YYYYMMDD 或 YYYY-MM-DD HH:mm")));
        unlock->setText(QDateTime::currentDateTimeUtc().toTimeZone(selectedZone).date().addDays(1).toString(QStringLiteral("yyyy-MM-dd")) + QStringLiteral(" 00:00"));
        recoveryRecipient->setPlaceholderText(uiText(QStringLiteral("托管公钥（age1…）")));
        recoveryRecipient->setToolTip(uiText(QStringLiteral("托管方保管私钥并在到期后公开。不同发布时间应使用不同的公钥。")));
        input->setPlaceholderText(uiText(QStringLiteral("将一个文件或文件夹拖到窗口")));
        input->setObjectName(QStringLiteral("sourcePath"));
        recoveryRecipient->setObjectName(QStringLiteral("recoveryRecipient"));
        output->setPlaceholderText(uiText(QStringLiteral("选择原件后自动填写")));
        output->setObjectName(QStringLiteral("outputPath"));
        unlock->setObjectName(QStringLiteral("unlock"));
        localTimePreview->setObjectName(QStringLiteral("localTimePreview"));
        utcTimePreview->setObjectName(QStringLiteral("utcTimePreview"));
        for (auto *preview : {localTimePreview, utcTimePreview}) {
            preview->setTextFormat(Qt::PlainText);
            preview->setWordWrap(true);
        }
        auto *timePreview = new QWidget;
        auto *timeLayout = new QVBoxLayout(timePreview);
        timeLayout->setContentsMargins(0, 0, 0, 0);
        timeLayout->setSpacing(3);
        timeLayout->addWidget(localTimePreview);
        timeLayout->addWidget(utcTimePreview);
        useRecovery->setObjectName(QStringLiteral("useRecovery"));
        removeSource->setObjectName(QStringLiteral("removeSource"));
        recoveryRecipient->setEnabled(false);
        recoveryRecipient->setAccessibleName(uiText(QStringLiteral("托管公钥")));
        connect(useRecovery, &QCheckBox::toggled, recoveryRecipient, &QWidget::setEnabled);

        layout->addRow(uiText(QStringLiteral("原件")), pathRow(input, {file, folder}));
        layout->addRow(uiText(QStringLiteral("加密包")), pathRow(output, {save}));
        auto *unlockRow = pathRow(unlock, {pickDate, pickTime});
        layout->addRow(uiText(QStringLiteral("解锁时间")), unlockRow);
        static_cast<QLabel *>(layout->labelForField(unlockRow))->setBuddy(unlock);
        layout->addRow(QString(), timePreview);
        auto *recoveryRow = new QHBoxLayout;
        recoveryRow->setSpacing(6);
        recoveryRow->addWidget(useRecovery);
        recoveryRow->addWidget(recoveryRecipient, 1);
        layout->addRow(recoveryRow);
        connect(recoveryRecipient, &QLineEdit::textChanged, this, [this] {
            recoveryUnlockUtc = parseUnlock(unlock->text(), selectedZone).toUTC();
        });
        auto *actions = new QHBoxLayout;
        actions->addWidget(removeSource);
        actions->addStretch();
        actions->addWidget(seal);
        layout->addRow(actions);

        connect(file, &QPushButton::clicked, this, [this] {
            setInput(QFileDialog::getOpenFileName(this, uiText(QStringLiteral("选择原文件"))));
        });
        connect(folder, &QPushButton::clicked, this, [this] {
            setInput(QFileDialog::getExistingDirectory(this, uiText(QStringLiteral("选择原文件夹"))));
        });
        connect(save, &QPushButton::clicked, this, [this] {
            const auto selected = QFileDialog::getSaveFileName(this, uiText(QStringLiteral("保存加密包")), output->text(), sealFilter());
            if (!selected.isEmpty()) {
                output->setText(selected.endsWith(QStringLiteral(".sealer"), Qt::CaseInsensitive)
                                    ? selected : selected + QStringLiteral(".sealer"));
            }
        });
        connect(unlock, &QLineEdit::textChanged, this, [this] {
            updateTimePreview();
            clearStaleRecipient();
        });
        connect(seal, &QPushButton::clicked, this, [this] { startSeal(); });
        updateTimePreview();
        return page;
    }

    QWidget *restorePage()
    {
        auto *page = new QWidget;
        auto *layout = form(page);
        auto *packageButton = new QPushButton(uiText(QStringLiteral("浏览")));
        auto *directoryButton = new QPushButton(uiText(QStringLiteral("浏览")));
        auto *credentialButton = new QPushButton(uiText(QStringLiteral("浏览")));
        auto *restore = new QPushButton(uiText(QStringLiteral("开始恢复")));
        restore->setObjectName(QStringLiteral("primary"));
        restoreMode->addItems({uiText(QStringLiteral("在线获取 Quicknet 信标")), uiText(QStringLiteral("使用已保存的信标")),
                               uiText(QStringLiteral("使用托管方发布的恢复私钥"))});
        package->setPlaceholderText(uiText(QStringLiteral("将一个 .sealer 加密包拖到窗口")));
        keepBeacon->setChecked(true);
        layout->addRow(uiText(QStringLiteral("加密包")), pathRow(package, {packageButton}));
        layout->addRow(uiText(QStringLiteral("恢复至")), pathRow(directory, {directoryButton}));
        layout->addRow(uiText(QStringLiteral("解锁方式")), restoreMode);
        auto *credentialRow = pathRow(credential, {credentialButton});
        auto *credentialLabel = new QLabel(uiText(QStringLiteral("信标或私钥")));
        layout->addRow(credentialLabel, credentialRow);
        layout->addRow(QString(), keepBeacon);
        layout->addRow(restore);
        layout->setAlignment(restore, Qt::AlignRight);
        credentialRow->hide();
        credentialLabel->hide();
        connect(restoreMode, &QComboBox::currentIndexChanged, this, [this, credentialRow, credentialLabel](int index) {
            credential->clear();
            credentialRow->setVisible(index != 0);
            credentialLabel->setVisible(index != 0);
            keepBeacon->setEnabled(index == 0);
        });
        connect(packageButton, &QPushButton::clicked, this, [this] {
            const auto selected = QFileDialog::getOpenFileName(this, uiText(QStringLiteral("打开加密包")), package->text(), sealFilter());
            setPackage(selected);
        });
        connect(directoryButton, &QPushButton::clicked, this, [this] {
            const auto selected = QFileDialog::getExistingDirectory(this, uiText(QStringLiteral("选择恢复目录")), directory->text());
            if (!selected.isEmpty()) {
                directory->setText(selected);
            }
        });
        connect(credentialButton, &QPushButton::clicked, this, [this] {
            const auto selected = QFileDialog::getOpenFileName(this, uiText(QStringLiteral("打开信标或恢复私钥")));
            if (!selected.isEmpty()) {
                credential->setText(selected);
            }
        });
        connect(restore, &QPushButton::clicked, this, [this] { startRestore(); });
        return page;
    }

    void setPackage(const QString &selected)
    {
        if (selected.isEmpty()) {
            return;
        }
        if (directory->text().isEmpty() || (!package->text().isEmpty()
            && QDir(directory->text()) == QFileInfo(package->text()).absoluteDir())) {
            directory->setText(QDir::toNativeSeparators(QFileInfo(selected).absolutePath()));
        }
        package->setText(QDir::toNativeSeparators(selected));
    }

    void setInput(const QString &selected)
    {
        if (!selected.isEmpty()) {
            input->setText(QDir::toNativeSeparators(selected));
            const auto name = QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".sealer");
            output->setText(QDir::toNativeSeparators(QFileInfo(selected).absoluteDir().filePath(name)));
        }
    }

    void updateTimePreview()
    {
        const auto at = parseUnlock(unlock->text(), selectedZone);
        utcTimePreview->setVisible(at.isValid());
        if (!at.isValid()) {
            localTimePreview->setText(uiText(QStringLiteral("请输入 YYYYMMDD 或 YYYY-MM-DD HH:mm，仅填日期按 00:00 解锁。")));
            return;
        }
        const QString local = localUnlockText(at);
        localTimePreview->setText(at <= QDateTime::currentDateTime()
            ? local + uiText(QStringLiteral(" · 请选择未来时间")) : local);
        utcTimePreview->setText(utcTimeText(at));
    }

    bool clearStaleRecipient()
    {
        if (recoveryRecipient->text().trimmed().isEmpty()
            || recoveryUnlockUtc == parseUnlock(unlock->text(), selectedZone).toUTC()) {
            return false;
        }
        recoveryRecipient->clear();
        status->setText(uiText(QStringLiteral("解锁时间已更改，旧托管公钥已清除。如需备用恢复，请填写对应新时间的公钥。")));
        return true;
    }

    void startSeal()
    {
        const auto at = parseUnlock(unlock->text(), selectedZone);
        // Check that the custodian key still matches the selected unlock instant.
        if (clearStaleRecipient()) {
            showError(status->text());
            return;
        }
        if (input->text().trimmed().isEmpty() || output->text().trimmed().isEmpty() || !at.isValid()
            || at <= QDateTime::currentDateTime()) {
            showError(uiText(QStringLiteral("请选择原件和加密包路径，并输入未来的有效日期或时间。")));
            return;
        }
        QStringList args{QStringLiteral("seal"), QStringLiteral("--input"), input->text().trimmed(),
                         QStringLiteral("--output"), output->text().trimmed(),
                         QStringLiteral("--until"), at.toUTC().toString(Qt::ISODate)};
        if (useRecovery->isChecked()) {
            if (recoveryRecipient->text().trimmed().isEmpty()) {
                showError(uiText(QStringLiteral("请填写托管公钥，或取消勾选备用恢复。")));
                recoveryRecipient->setFocus();
                return;
            }
            args << QStringLiteral("--recovery-recipient") << recoveryRecipient->text().trimmed();
        }
        if (removeSource->isChecked()) {
            QMessageBox prompt(QMessageBox::Question, uiText(QStringLiteral("确认封存")),
                uiText(QStringLiteral("加密包保存并通过校验后将删除原件。"))
                    + QStringLiteral("\n\n") + localUnlockText(at) + QLatin1Char('\n') + utcTimeText(at),
                QMessageBox::Ok | QMessageBox::Cancel, this);
            prompt.setTextFormat(Qt::PlainText);
            if (!useRecovery->isChecked()) {
                prompt.setInformativeText(uiText(QStringLiteral("此包仅依赖 Quicknet。目标信标若未发布，将无法恢复。")));
            }
            prompt.setDefaultButton(QMessageBox::Cancel);
            if (prompt.exec() != QMessageBox::Ok) {
                return;
            }
            args << QStringLiteral("--delete");
        }
        start(args);
    }

    void startRestore()
    {
        const int mode = restoreMode->currentIndex();
        if (package->text().trimmed().isEmpty() || directory->text().trimmed().isEmpty()
            || (mode != 0 && credential->text().trimmed().isEmpty())) {
            showError(uiText(QStringLiteral("请选择加密包、恢复目录和所需的解锁文件。")));
            return;
        }
        QStringList args{QStringLiteral("restore"), QStringLiteral("--input"), package->text().trimmed(),
                         QStringLiteral("--output"), directory->text().trimmed()};
        if (mode != 0) {
            args << (mode == 1 ? QStringLiteral("--beacon") : QStringLiteral("--identity"))
                 << credential->text().trimmed();
        }
        if (mode == 0 && keepBeacon->isChecked()) {
            args << QStringLiteral("--save-beacon")
                 << QDir(directory->text().trimmed()).filePath(QFileInfo(package->text().trimmed()).fileName() + QStringLiteral(".beacon.json"));
        }
        start(args);
    }

    void start(const QStringList &args)
    {
        buffer.clear();
        failure.clear();
        warnings.clear();
        completed = false;
        tabs->setEnabled(false);
        settingsMenu->setEnabled(false);
        progress->show();
        status->setText(uiText(QStringLiteral("正在启动…")));
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("SEALER_LANGUAGE"), english ? QStringLiteral("en") : QStringLiteral("zh_CN"));
        process.setProcessEnvironment(environment);
        process.setArguments(args);
        process.start();
    }

    void readEvents()
    {
        buffer += process.readAllStandardOutput();
        qsizetype end;
        while ((end = buffer.indexOf('\n')) != -1) {
            const auto message = QJsonDocument::fromJson(buffer.left(end)).object();
            buffer.remove(0, end + 1);
            const auto type = message.value(QStringLiteral("type")).toString();
            const auto details = message.value(QStringLiteral("message")).toString();
            const auto path = message.value(QStringLiteral("path")).toString();
            if (type == QStringLiteral("progress")) {
                status->setText(details);
            } else if (type == QStringLiteral("warning")) {
                warnings << QStringLiteral("%1\n%2").arg(path, details);
            } else if (type == QStringLiteral("error")) {
                const auto beaconAt = QDateTime::fromString(message.value(QStringLiteral("unlock")).toString(), Qt::ISODate)
                    .toTimeZone(selectedZone);
                failure = errorEventText(message, beaconAt);
            } else if (type == QStringLiteral("sealed") || type == QStringLiteral("restored")) {
                completed = true;
                const auto beaconAt = QDateTime::fromString(message.value(QStringLiteral("unlock")).toString(), Qt::ISODate)
                    .toTimeZone(selectedZone);
                const auto next = beaconAt.isValid() ? QLatin1Char('\n') + beaconTimeText(beaconAt) : QString();
                status->setText(details + QStringLiteral("\n") + path + next);
            }
        }
    }

    void finish(const QString &error)
    {
        progress->hide();
        tabs->setEnabled(true);
        settingsMenu->setEnabled(true);
        if (!error.isEmpty()) {
            status->setText(error);
            showError(error);
        }
        if (!warnings.isEmpty()) {
            QMessageBox dialog(QMessageBox::Warning, uiText(QStringLiteral("操作提示")),
                uiText(QStringLiteral("有 %1 项未完成，可展开查看路径和原因。")).arg(warnings.size()), QMessageBox::Ok, this);
            dialog.setDetailedText(warnings.join(QStringLiteral("\n\n")));
            dialog.exec();
        }
    }

    void showError(const QString &message)
    {
        QMessageBox dialog(QMessageBox::Warning, QStringLiteral("Sealer"), message, QMessageBox::Ok, this);
        dialog.setTextFormat(Qt::PlainText);
        dialog.exec();
    }

    QSettings settings{QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("Sealer"), QStringLiteral("Sealer")};
    QTranslator qtTranslator;
    QTimeZone selectedZone{QByteArrayLiteral("Asia/Shanghai")};
    QMenu *settingsMenu = nullptr;
    QAction *chineseAction = nullptr;
    QAction *englishAction = nullptr;
    QProcess process;
    QDialog *helpDialog = nullptr;
    QTabWidget *helpTabs = nullptr;
    QTabWidget *tabs = new QTabWidget;
    QProgressBar *progress = new QProgressBar;
    QLabel *status = new QLabel(uiText(QStringLiteral("就绪")));
    QLineEdit *input = new QLineEdit;
    QLineEdit *output = new QLineEdit;
    QLineEdit *unlock = new QLineEdit;
    QLabel *localTimePreview = new QLabel;
    QLabel *utcTimePreview = new QLabel;
    QLineEdit *recoveryRecipient = new QLineEdit;
    FramedCheckBox *useRecovery = new FramedCheckBox(uiText(QStringLiteral("备用恢复")));
    QDateTime recoveryUnlockUtc;
    FramedCheckBox *removeSource = new FramedCheckBox(uiText(QStringLiteral("封存成功后删除原件")));
    QLineEdit *package = new QLineEdit;
    QLineEdit *directory = new QLineEdit;
    QLineEdit *credential = new QLineEdit;
    QComboBox *restoreMode = new QComboBox;
    QCheckBox *keepBeacon = new QCheckBox(uiText(QStringLiteral("保存公开信标，供以后离线恢复")));
    QByteArray buffer;
    QString failure;
    QStringList warnings;
    bool completed = false;
};

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setStyle(QStringLiteral("Fusion"));
    QPalette palette;
    palette.setColor(QPalette::Window, QColor("#191b1e"));
    palette.setColor(QPalette::WindowText, QColor("#edeef0"));
    palette.setColor(QPalette::Base, QColor("#202226"));
    palette.setColor(QPalette::Text, QColor("#edeef0"));
    palette.setColor(QPalette::Button, QColor("#282a2e"));
    palette.setColor(QPalette::ButtonText, QColor("#edeef0"));
    palette.setColor(QPalette::Highlight, QColor("#f7b537"));
    palette.setColor(QPalette::HighlightedText, QColor("#191b1e"));
    palette.setColor(QPalette::PlaceholderText, QColor("#a3a7ad"));
    app.setPalette(palette);
    SealerWindow window;
    window.show();
    if (app.arguments().contains(QStringLiteral("--smoke-test"))) {
        QTimer::singleShot(0, &app, &QApplication::quit);
    }
    return app.exec();
}
