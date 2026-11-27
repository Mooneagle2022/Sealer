// Exercise the real window and its settings actions without changing user settings.
#define main sealerApplicationMain
#include "main.cpp"
#undef main
#include <QTemporaryDir>
#include <stdexcept>
#include <iostream>

static void require(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

static QAction *action(SealerWindow &window, const QString &text)
{
    for (auto *item : window.findChildren<QAction *>())
        if (item->text() == text)
            return item;
    throw std::runtime_error("Action not found");
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir temporary;
    require(temporary.isValid(), "Cannot isolate test settings");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temporary.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, temporary.path());
    try {
        const QTimeZone beijing(QByteArrayLiteral("Asia/Shanghai"));
        const QTimeZone newYork(QByteArrayLiteral("America/New_York"));
        require(beijing.isValid() && newYork.isValid(), "Required zones unavailable");
        require(parseUnlock(QStringLiteral("20261203"), beijing).toUTC()
                    == QDateTime::fromString(QStringLiteral("2026-12-02T16:00:00Z"), Qt::ISODate), "Beijing date-only conversion failed");
        require(parseUnlock(QStringLiteral("2026-12-03 14:30"), beijing).toUTC()
                    == QDateTime::fromString(QStringLiteral("2026-12-03T06:30:00Z"), Qt::ISODate), "Beijing time conversion failed");
        require(parseUnlock(QStringLiteral("2026-07-03 14:30"), newYork).offsetFromUtc() == -4 * 3600, "Summer DST failed");
        require(parseUnlock(QStringLiteral("2026-12-03 14:30"), newYork).offsetFromUtc() == -5 * 3600, "Winter DST failed");
        require(!parseUnlock(QStringLiteral("2026-03-08 02:30"), newYork).isValid(), "Nonexistent DST time accepted");
        require(!parseUnlock(QStringLiteral("20260230"), beijing).isValid(), "Invalid date accepted");
        require(!parseUnlock(QStringLiteral("20261203 25:00"), beijing).isValid(), "Invalid time accepted");
        const auto beaconError = QJsonDocument::fromJson(R"JSON({
            "type": "error", "message": "legacy message 2026-12-02T16:00:00Z",
            "unlock": "2026-12-02T16:00:00Z",
            "beaconFailure": {"round": 34474612, "reason": "信标入口返回 HTTP 404"}
        })JSON").object();
        const auto beaconAt = QDateTime::fromString(beaconError.value(QStringLiteral("unlock")).toString(), Qt::ISODate);
        const auto error = errorEventText(beaconError, beaconAt.toTimeZone(beijing));
        require(error.startsWith(QStringLiteral("未获得第 34474612 轮信标。\n\n"
            "目标信标时间（北京时间，UTC+08:00）：2026-12-03 00:00:00\n同一时刻（UTC）：2026-12-02 16:00:00"))
            && error.endsWith(QStringLiteral("信标入口返回 HTTP 404")), "Warning did not show separate local and UTC beacon times");
        require(errorEventText(beaconError, QDateTime()) == beaconError.value(QStringLiteral("message")).toString(),
                "Missing beacon time discarded the original error");
        {
            SealerWindow window;
            auto *tabs = window.findChild<QTabWidget *>();
            require(tabs->tabText(0) == QStringLiteral("封存"), "Default language is not Chinese");
            auto *unlock = window.findChild<QLineEdit *>(QStringLiteral("unlock"));
            auto *source = window.findChild<QLineEdit *>(QStringLiteral("sourcePath"));
            auto *output = window.findChild<QLineEdit *>(QStringLiteral("outputPath"));
            auto *recipient = window.findChild<QLineEdit *>(QStringLiteral("recoveryRecipient"));
            auto *localPreview = window.findChild<QLabel *>(QStringLiteral("localTimePreview"));
            auto *utcPreview = window.findChild<QLabel *>(QStringLiteral("utcTimePreview"));
            window.show();
            auto *toggle = window.findChild<QCheckBox *>(QStringLiteral("useRecovery"));
            auto *removeSource = window.findChild<QCheckBox *>(QStringLiteral("removeSource"));
            auto checkRecoveryLayout = [&] {
                auto *page = tabs->widget(0);
                auto geometry = [&] {
                    QApplication::processEvents();
                    QList<QRect> positions;
                    for (QWidget *widget : QList<QWidget *>{source, output, unlock, localPreview, utcPreview,
                             toggle, recipient, removeSource, page->findChild<QPushButton *>(QStringLiteral("primary"))}) {
                        positions.append(QRect(widget->mapTo(&window, QPoint()), widget->size()));
                    }
                    return positions;
                };
                const auto before = geometry();
                require(recipient->isVisible() && !recipient->isEnabled(), "Unchecked recovery field should be visible and disabled");
                for (auto *box : {toggle, removeSource})
                    require(box->width() >= box->sizeHint().width() && box->height() >= 32, "Option clipped or too small");
                toggle->click();
                require(geometry() == before && recipient->isEnabled(), "Enabling backup recovery shifted the form");
                toggle->click();
                require(geometry() == before && !recipient->isEnabled(), "Disabling backup recovery shifted the form");
            };
            checkRecoveryLayout();
            unlock->setText(QStringLiteral("20991203"));
            const auto localMidnight = QStringLiteral("计划解锁（北京时间，UTC+08:00）：2099-12-03 00:00");
            const auto utcMidnight = QStringLiteral("同一时刻（UTC）：2099-12-02 16:00");
            require(localPreview->text() == localMidnight && utcPreview->text() == utcMidnight,
                    "Beijing midnight preview did not distinguish the local and UTC dates");
            source->setText(QStringLiteral("E:\\测试\\原件.txt"));
            output->setText(QStringLiteral("E:\\测试\\原件.sealer"));
            toggle->click();
            QString errorMessage;
            QTimer::singleShot(0, [&] {
                if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                    errorMessage = dialog->text();
                    dialog->accept();
                }
            });
            tabs->widget(0)->findChild<QPushButton *>(QStringLiteral("primary"))->click();
            require(errorMessage == uiText(QStringLiteral("请填写托管公钥，或取消勾选备用恢复。")), "Missing public key accepted");
            recipient->setText(QStringLiteral("age1-test-key"));
            toggle->click();
            removeSource->setChecked(true);
            QString confirmation;
            bool defaultsToCancel = false;
            QTimer::singleShot(0, [&] {
                if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                    confirmation = dialog->text();
                    require(!dialog->informativeText().isEmpty(), "Disabled recovery key suppressed deletion warning");
                    defaultsToCancel = dialog->defaultButton() == dialog->button(QMessageBox::Cancel);
                    dialog->reject();
                }
            });
            tabs->widget(0)->findChild<QPushButton *>(QStringLiteral("primary"))->click();
            require(confirmation.endsWith(localMidnight + QLatin1Char('\n') + utcMidnight),
                    "Seal confirmation did not show the local then UTC date");
            require(defaultsToCancel, "Seal confirmation no longer defaults to cancel");
            unlock->setText(QStringLiteral("20990230"));
            require(utcPreview->isHidden() && localPreview->text().startsWith(QStringLiteral("请输入")),
                    "Invalid date displayed an old UTC conversion");
            unlock->setText(QStringLiteral("2099-12-03 14:30"));
            auto *pickDate = window.findChild<QPushButton *>(QStringLiteral("pickDate"));
            require(pickDate && pickDate->text() == QStringLiteral("日历"), "Calendar button missing");
            QDate initiallySelected;
            QTimer::singleShot(0, [&] {
                if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                    auto *calendar = dialog->findChild<QCalendarWidget *>();
                    if (calendar) {
                        initiallySelected = calendar->selectedDate();
                        calendar->setSelectedDate(QDate(2099, 12, 4));
                    }
                    dialog->reject();
                }
            });
            pickDate->click();
            require(initiallySelected == QDate(2099, 12, 3) && unlock->text() == QStringLiteral("2099-12-03 14:30"),
                    "Calendar did not open on the entered date or changed it on cancel");
            QTimer::singleShot(0, [&] {
                if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                    if (auto *calendar = dialog->findChild<QCalendarWidget *>())
                        calendar->setSelectedDate(QDate(2099, 12, 4));
                    dialog->accept();
                }
            });
            pickDate->click();
            require(unlock->text() == QStringLiteral("2099-12-04 14:30")
                        && utcPreview->text() == QStringLiteral("同一时刻（UTC）：2099-12-04 06:30"),
                    "Picking a date did not retain the time and refresh its conversion");
            auto *pickTime = window.findChild<QPushButton *>(QStringLiteral("pickTime"));
            require(pickTime && pickTime->text() == QStringLiteral("时钟"), "Clock button missing");
            auto exerciseClock = [&](bool accept) {
                bool opened = false;
                QTimer::singleShot(0, [&] {
                    auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                    if (!dialog)
                        return;
                    const auto lists = dialog->findChildren<QListWidget *>();
                    auto *box = dialog->findChild<QDialogButtonBox *>();
                    if (lists.size() != 2 || !box) {
                        dialog->reject();
                        return;
                    }
                    opened = lists[0]->count() == 24 && lists[1]->count() == 60
                        && lists[0]->currentRow() == 14 && lists[1]->currentRow() == 30
                        && lists[0]->accessibleName() == uiText(QStringLiteral("小时"))
                        && lists[1]->accessibleName() == uiText(QStringLiteral("分钟"));
                    lists[0]->setCurrentRow(23);
                    lists[1]->setCurrentRow(59);
                    box->button(accept ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
                });
                pickTime->click();
                require(opened, "Clock did not open with the expected hours, minutes and selection");
            };
            exerciseClock(true);
            require(unlock->text() == QStringLiteral("2099-12-04 23:59")
                        && utcPreview->text().endsWith(QStringLiteral("2099-12-04 15:59")),
                    "Clock did not preserve the date or refresh the UTC preview");
            unlock->setText(QStringLiteral("2099-12-03 14:30"));
            recipient->setText(QStringLiteral("age1-test-key"));
            action(window, QStringLiteral("English"))->trigger();
            checkRecoveryLayout();
            require(window.findChild<QTabWidget *>()->tabText(0) == QStringLiteral("Seal"), "English tab translation failed");
            require(pickDate->text() == QStringLiteral("Calendar"), "Calendar button translation failed");
            require(pickTime->text() == QStringLiteral("Clock"), "Clock button translation failed");
            exerciseClock(false);
            require(unlock->text() == QStringLiteral("2099-12-03 14:30"), "Cancel changed the unlock time");
            require(localPreview->text() == QStringLiteral("Scheduled unlock (Beijing time, UTC+08:00): 2099-12-03 14:30")
                        && utcPreview->text() == QStringLiteral("Same time in UTC: 2099-12-03 06:30"),
                    "Unlock preview translation failed");
            require(source->text() == QStringLiteral("E:\\测试\\原件.txt"), "Language switch changed user input");
            require(!recipient->text().isEmpty(), "Language switch cleared key");
            action(window, QStringLiteral("Getting started"))->trigger();
            bool foundEnglishHelp = false;
            for (auto *browser : window.findChildren<QTextBrowser *>())
                foundEnglishHelp |= browser->toPlainText().contains(QStringLiteral("Beijing"));
            require(foundEnglishHelp, "English help unavailable");
            action(window, QStringLiteral("简体中文"))->trigger();
            require(window.findChild<QTabWidget *>()->tabText(0) == QStringLiteral("封存"), "Chinese round-trip failed");
            QTimer::singleShot(0, [&] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                require(dialog != nullptr, "Time zone dialog missing");
                auto *zones = dialog->findChild<QListWidget *>(QStringLiteral("timeZoneSelector"));
                auto *search = dialog->findChild<QLineEdit *>();
                search->setText(QStringLiteral("nonexistent_timezone"));
                require(!zones->currentItem(), "Empty search selected a zone");
                search->setText(QStringLiteral("纽约"));
                require(zones->currentItem() && zones->currentItem()->data(Qt::UserRole).toByteArray() == "America/New_York",
                        "Chinese city search failed");
                search->setText(QStringLiteral("new york"));
                require(!zones->currentItem()->isHidden(), "Case-insensitive city search failed");
                dialog->accept();
            });
            action(window, QStringLiteral("时区…"))->trigger();
            require(localPreview->text().contains(QStringLiteral("America/New_York，UTC-05:00"))
                        && utcPreview->text().endsWith(QStringLiteral("19:30")),
                    "Winter preview did not use the selected zone and date");
            require(recipient->text().isEmpty(), "Time zone change did not clear stale key");
            unlock->setText(QStringLiteral("2099-07-03 14:30"));
            require(localPreview->text().contains(QStringLiteral("America/New_York，UTC-04:00"))
                        && utcPreview->text().endsWith(QStringLiteral("18:30")),
                    "Summer preview did not use the selected zone and date");
            action(window, QStringLiteral("English"))->trigger();
        }
        {
            SealerWindow window;
            require(english, "Language not persisted");
            require(window.findChild<QLabel *>(QStringLiteral("localTimePreview"))->text().contains(QStringLiteral("America/New_York")),
                    "Time zone not persisted");
        }
        std::cout << "Time parsing, language switching, help, key invalidation, and persistence passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
