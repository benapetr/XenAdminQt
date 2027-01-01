#include <QtTest>
#include "xenadmin-ui/ConsoleView/sshcommand.h"
#include "xenlib/xencache.h"
#include "xenlib/utils/encryption.h"
#include "xenlib/xen/vif.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/network/connection.h"
#include "iconmanager.h"
#include "dialogs/savesearchdialog.h"
#include "dialogs/debugwindow.h"
#include "dialogs/closewithconnection.h"
#include <QPlainTextEdit>
#include <QTextDocument>
#include "settingspanels/perfmonalertoptionspage.h"
#include "settingspanels/customfieldsdisplaypage.h"
#include "dialogs/newcustomfielddialog.h"
#include "dialogs/actionprogressdialog.h"
#include "dialogs/vifdialog.h"
#include "controls/customtreeview.h"
#include "navigation/navigationbuttons.h"
#include "settingspanels/networkgeneraleditpage.h"
#include "settingspanels/perfmonalerteditpage.h"
#include "xenlib/xen/actions/delegatedasyncoperation.h"
#include "settingspanels/nrpeeditpage.h"
#include "settingspanels/clusteringeditpage.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/actions/network/unplugplugnetworkaction.h"
#include <QSpinBox>
#include <QRadioButton>
#include <QTableWidget>
#include <QDateTimeEdit>
#include "controls/xensearch/queryelement.h"
#include "controls/xensearch/resourceselectbutton.h"
#include "controls/xensearch/searcher.h"
#include "controls/xensearch/foldernavigator.h"
#include "controls/xensearch/groupingcontrol.h"
#include "xenlib/xensearch/grouping.h"
#include "xenlib/xensearch/queries.h"
#include "xenlib/xensearch/query.h"
#include "xenlib/xensearch/queryscope.h"
#include "xenlib/xensearch/search.h"
#include "xenlib/xen/network/connectionsmanager.h"
#include "xenlib/otherconfig/otherconfigandtagswatcher.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QVBoxLayout>
#include <QNetworkProxy>
#include <QTcpServer>
#include <QWheelEvent>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QDeadlineTimer>
#include <QDataStream>
#include "connectionprofile.h"
#include "settingsmanager.h"
#include "settingspanels/vmappliancestartorderpage.h"
#include "settingspanels/vmgroupvmspage.h"
#include "settingspanels/policysnapshottypepage.h"
#include "xenlib/xen/vmss.h"
#include "xenlib/xen/subject.h"
#include "xenlib/xen/role.h"
#include "xenlib/xen/session.h"
#include "dialogs/roleselectiondialog.h"
#include "dialogs/rbacwarningpage.h"
#include "titlebar.h"
#include "../xenlib/test_transportserver.h"
#include <QScopeGuard>
#include <QWizard>
#include "dialogs/resolvingsubjectsdialog.h"
#include "tabpages/adtabpage.h"
#include <QGroupBox>
#include <QStackedWidget>
#include "xenlib/xen/vmappliance.h"
#include "ConsoleView/ConsoleKeyHandler.h"
#include "ConsoleView/VNCGraphicsClient.h"
#include "xenlib/utils/vncdes.h"
#include <memory>

using namespace XenSearch;

class XenAdminUiTests : public QObject
{
    Q_OBJECT

    QTemporaryDir m_configDir;

    // Search editor helpers

    static int subRows(QueryElement* e) { return e->findChildren<QueryElement*>(QString(), Qt::FindDirectChildrenOnly).size(); }

    static void choose(QueryElement* e, const QString& typeName)
    {
        QComboBox* combo = e->findChildren<QComboBox*>(QString(), Qt::FindDirectChildrenOnly).first();
        // Without a search scope the types kept for older saved searches are offered too, before
        // their replacements of the same name (e.g. "Pool"); take the current one
        int index = -1;
        for (int i = 0; i < combo->count(); ++i)
            if (combo->itemText(i) == typeName)
                index = i;
        QVERIFY2(index >= 0, qPrintable(typeName));
        combo->setCurrentIndex(index);
        emit combo->activated(index);
    }

    static QueryElement* topElement(Searcher* searcher)
    {
        return searcher->findChild<QueryElement*>();
    }

    static QStringList offered(QueryElement* e)
    {
        QComboBox* combo = e->findChildren<QComboBox*>(QString(), Qt::FindDirectChildrenOnly).first();
        QStringList items;
        for (int i = 0; i < combo->count(); ++i)
            items << combo->itemText(i);
        return items;
    }

    // A fake VNC server end for VNCGraphicsClient tests
    struct VncPair
    {
        QTcpServer server;
        QTcpSocket* clientSide = nullptr;
        QTcpSocket* serverSide = nullptr;
    };

    static bool openVncPair(VncPair& pair)
    {
        if (!pair.server.listen(QHostAddress::LocalHost))
            return false;
        pair.clientSide = new QTcpSocket();
        pair.clientSide->connectToHost(QHostAddress::LocalHost, pair.server.serverPort());
        if (!pair.clientSide->waitForConnected(2000) || !pair.server.waitForNewConnection(2000))
            return false;
        pair.serverSide = pair.server.nextPendingConnection();
        return pair.serverSide != nullptr;
    }

    static QByteArray readFromClient(QTcpSocket* serverSide, int count)
    {
        QDeadlineTimer deadline(3000);
        while (serverSide->bytesAvailable() < count && !deadline.hasExpired())
            QTest::qWait(5);
        return serverSide->read(count);
    }

    static QByteArray serverInit()
    {
        QByteArray init;
        QDataStream out(&init, QIODevice::WriteOnly);
        out << quint16(4) << quint16(3)                      // framebuffer size
            << quint8(32) << quint8(24) << quint8(0) << quint8(1) // bpp, depth, big endian, true colour
            << quint16(255) << quint16(255) << quint16(255)  // RGB max
            << quint8(16) << quint8(8) << quint8(0)          // RGB shift
            << quint8(0) << quint8(0) << quint8(0)           // padding
            << quint32(4);
        init.append("test");
        return init;
    }

private slots:
    void initTestCase()
    {
        // Keep SettingsManager (used by the VNC client) away from the real settings
        QVERIFY(this->m_configDir.isValid());
        SettingsManager::SetConfigDir(this->m_configDir.path());
    }

    void debugHistoryKeepsOnlyRecentLines()
    {
        SettingsManager& settings = SettingsManager::instance();
        const int previousLimit = settings.GetDebugConsoleMaxLines();
        const auto restoreLimit = qScopeGuard([&settings, previousLimit]() { settings.SetDebugConsoleMaxLines(previousLimit); });
        settings.SetDebugConsoleMaxLines(10000);
        DebugWindow window;
        window.toggleAutoScroll(false);
        QPlainTextEdit* log = window.findChild<QPlainTextEdit*>("logTextEdit");
        QLabel* counter = window.findChild<QLabel*>("messageCountLabel");
        QVERIFY(log);
        QVERIFY(counter);
        const int limit = log->document()->maximumBlockCount();
        QCOMPARE(limit, 10000);

        for (int i = 0; i < limit + 3; ++i)
            window.appendMessage(QString("line %1").arg(i));

        QCOMPARE(log->document()->blockCount(), limit);
        QVERIFY(log->toPlainText().startsWith("line 3\n"));
        QVERIFY(log->toPlainText().endsWith(QString("line %1").arg(limit + 2)));
        QCOMPARE(counter->text(), QString("Messages: %1 (last %2 lines)").arg(limit + 3).arg(limit));

        // Multi-line messages must obey the same line limit.
        window.appendMessage("a\nb\nc");
        QCOMPARE(log->document()->blockCount(), limit);
        QVERIFY(log->toPlainText().endsWith("a\nb\nc"));

        // Changes apply immediately to an existing window and trim old lines.
        settings.SetDebugConsoleMaxLines(3);
        QCOMPARE(log->document()->maximumBlockCount(), 3);
        QCOMPARE(log->toPlainText(), QString("a\nb\nc"));
        QVERIFY(counter->text().endsWith("(last 3 lines)"));

        settings.SetDebugConsoleMaxLines(0);
        QCOMPARE(log->document()->maximumBlockCount(), 0);
        for (int i = 0; i < 10; ++i)
            window.appendMessage(QString("unlimited %1").arg(i));
        QCOMPARE(log->document()->blockCount(), 13);
        QVERIFY(!counter->text().contains("last"));

        settings.SetDebugConsoleMaxLines(2);
        QCOMPARE(log->document()->blockCount(), 2);
        QCOMPARE(log->toPlainText(), QString("unlimited 8\nunlimited 9"));

        window.clearLog();
        QVERIFY(log->toPlainText().isEmpty());
        QCOMPARE(counter->text(), QString("Messages: 0"));
    }

    void debugHistoryLimitIsSaved()
    {
        SettingsManager& settings = SettingsManager::instance();
        const int previousLimit = settings.GetDebugConsoleMaxLines();
        const auto restoreLimit = qScopeGuard([&settings, previousLimit]()
        {
            settings.SetDebugConsoleMaxLines(previousLimit);
            settings.Sync();
        });
        settings.SetDebugConsoleMaxLines(321);
        settings.Sync();
        QSettings stored(settings.GetFileName(), QSettings::IniFormat);
        QCOMPARE(stored.value("Debug/maxLines").toInt(), 321);

        settings.SetDebugConsoleMaxLines(0);
        settings.Load();
        QCOMPARE(settings.GetDebugConsoleMaxLines(), 321);
    }

    void systemProxyIsUsed()
    {
        SettingsManager& settings = SettingsManager::instance();
        const auto direct = qScopeGuard([&settings]()
        {
            settings.SetConnectionProxySetting(SettingsManager::DirectConnection);
            settings.ApplyProxySettings();
        });
        settings.SetConnectionProxySetting(SettingsManager::SystemProxy);
        settings.ApplyProxySettings();
        QVERIFY(QNetworkProxyFactory::usesSystemConfiguration());
        settings.SetConnectionProxySetting(SettingsManager::DirectConnection);
        settings.ApplyProxySettings();
        QVERIFY(!QNetworkProxyFactory::usesSystemConfiguration());
        QCOMPARE(QNetworkProxy::applicationProxy().type(), QNetworkProxy::NoProxy);
    }

    void vncPasswordsAreRememberedPerVm()
    {
        SettingsManager& settings = SettingsManager::instance();
        QString password = "unchanged";
        QVERIFY(!settings.GetVNCPassword("vm-1", &password));

        const QString secret = "s3cret";
        settings.SetVNCPassword("vm-1", &secret);
        QVERIFY(settings.GetVNCPassword("vm-1", &password));
        QCOMPARE(password, secret);

        // An empty password is known (a passwordless login worked), unlike none
        const QString empty;
        settings.SetVNCPassword("vm-2", &empty);
        QVERIFY(settings.GetVNCPassword("vm-2", &password));
        QVERIFY(password.isEmpty());

        settings.SetVNCPassword("vm-1", nullptr);
        QVERIFY(!settings.GetVNCPassword("vm-1", &password));

        // Saved with the session, and not in plain text
        settings.SetVNCPassword("vm-1", &secret);
        QSettings stored(settings.GetFileName(), QSettings::IniFormat);
        const QString storedValue = stored.value("VNCPasswords/vm-1").toString();
        QVERIFY(!storedValue.isEmpty());
        QVERIFY(!storedValue.contains(secret));
    }

    void savedPasswordsNeedThePrivateKeyFile()
    {
        SettingsManager& settings = SettingsManager::instance();
        const QFile::Permissions others = QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther;
        const QString keyPath = QFileInfo(settings.GetFileName()).absoluteDir().filePath("XenAdminQt.key");
        QFile keyFile(keyPath);
        QVERIFY(keyFile.open(QIODevice::ReadOnly));
        const QByteArray key = keyFile.readAll();
        keyFile.close();
        QCOMPARE(key.size(), 32);

        const QString secret = QString::fromUtf8("p\xc3\xa1ss, \"w\";=rd");
        settings.SetConnectionProxyPassword(secret);
        settings.SetVNCPassword("vm-key", &secret); // Saves the file
#ifndef Q_OS_WIN
        QVERIFY(!(QFile::permissions(keyPath) & others));
        QVERIFY(!(QFile::permissions(settings.GetFileName()) & others));
#endif
        QFile stored(settings.GetFileName());
        QVERIFY(stored.open(QIODevice::ReadOnly));
        const QByteArray content = stored.readAll();
        QVERIFY(content.contains("aes:"));
        QVERIFY(!content.contains(key.toHex()) && !content.contains(key.toBase64()));

        // The same key and passwords after a restart
        settings.Load();
        QString password;
        QVERIFY(settings.GetVNCPassword("vm-key", &password));
        QCOMPARE(password, secret);
        QCOMPARE(settings.GetConnectionProxyPassword(), secret);

        // Without the key the passwords are unknown, not garbage or the encrypted text
        QVERIFY(QFile::rename(keyPath, keyPath + ".away"));
        settings.Load();
        QVERIFY(QFile::exists(keyPath));
        QVERIFY(!settings.GetVNCPassword("vm-key", &password) || password != secret);
        QVERIFY(QFile::remove(keyPath) && QFile::rename(keyPath + ".away", keyPath));
        settings.Load();
        QVERIFY(settings.GetVNCPassword("vm-key", &password));
        QCOMPARE(password, secret);

        settings.SetConnectionProxyPassword(QString());
        settings.SetVNCPassword("vm-key", nullptr);
    }

    void lockedPasswordsAreKept()
    {
        SettingsManager& settings = SettingsManager::instance();
        const QByteArray mainKey(32, 'k');
        settings.SetRequirePass(true);
        settings.SetMainKey(mainKey);
        QVERIFY(!settings.ArePasswordsLocked());
        const auto load = [&settings](const QString& host)
        {
            for (const ConnectionProfile& profile : settings.LoadConnectionProfiles())
            {
                if (profile.GetHostname() == host)
                    return profile;
            }
            return ConnectionProfile();
        };
        for (const char* host : {"one", "two"})
        {
            ConnectionProfile profile(host, host, 443, "root", true);
            profile.SetPassword("server secret");
            settings.SaveConnectionProfile(profile);
        }
        const QString vnc = "vnc secret", other = "other secret";
        settings.SetVNCPassword("vm-locked", &vnc);

        // The next start, without the main password
        settings.SetMainKey(QByteArray());
        settings.Load();
        QVERIFY(settings.ArePasswordsLocked());
        ConnectionProfile one = load("one");
        QCOMPARE(one.GetPassword(), QString()); // and not the encrypted text
        QString password;
        QVERIFY(!settings.GetVNCPassword("vm-locked", &password));

        // Neither saving without a password nor with a new one replaces what is stored
        one.SetRememberPassword(false);
        one.SetFriendlyName("Pool one");
        settings.SaveConnectionProfile(one);
        one.SetRememberPassword(true);
        one.SetPassword(other);
        settings.SaveConnectionProfile(one);
        settings.SetVNCPassword("vm-locked", &other); // Only for this session
        QVERIFY(settings.GetVNCPassword("vm-locked", &password));
        QCOMPARE(password, other);
        settings.ForgetConnectionPassword("two", 443);
        settings.Sync();

        settings.Load();
        settings.SetMainKey(mainKey);
        QCOMPARE(load("one").GetPassword(), QString("server secret"));
        QCOMPARE(load("one").GetFriendlyName(), QString("Pool one"));
        QVERIFY(load("one").RememberPassword());
        QCOMPARE(load("two").GetHostname(), QString("two"));
        QCOMPARE(load("two").GetPassword(), QString());
        QVERIFY(settings.GetVNCPassword("vm-locked", &password));
        QCOMPARE(password, vnc);

        settings.SetVNCPassword("vm-locked", nullptr);
        settings.RemoveConnectionProfile("one");
        settings.RemoveConnectionProfile("two");
        settings.SetMainKey(QByteArray());
        settings.SetRequirePass(false);
    }

    void newMainPasswordKeepsSavedPasswords()
    {
        SettingsManager& settings = SettingsManager::instance();
        const auto cleanUp = qScopeGuard([&settings]()
        {
            for (const char* vm : {"vm-key", "vm-none", "vm-lost"})
                settings.SetVNCPassword(vm, nullptr);
            settings.RemoveConnectionProfile("key");
            settings.SetMainKey(QByteArray());
            settings.SetRequirePass(false);
            settings.Sync();
        });
        const QString secret = "vnc secret", none;
        ConnectionProfile profile("key", "key", 443, "root", true);
        profile.SetPassword("server secret");
        settings.SaveConnectionProfile(profile);
        settings.SetVNCPassword("vm-key", &secret);
        settings.SetVNCPassword("vm-none", &none);

        const auto check = [&settings, &secret](const QByteArray& key, const QByteArray& oldKey)
        {
            settings.ChangeMainKey(!key.isEmpty(), key, oldKey);
            settings.Sync();
            settings.SetMainKey(QByteArray()); // As after a restart
            settings.Load();
            settings.SetMainKey(key);
            QString server, vnc, empty = "x";
            for (const ConnectionProfile& saved : settings.LoadConnectionProfiles())
            {
                if (saved.GetHostname() == "key")
                    server = saved.GetPassword();
            }
            return settings.GetRequirePass() == !key.isEmpty() && server == "server secret"
                && settings.GetVNCPassword("vm-key", &vnc) && vnc == secret && settings.GetVNCPassword("vm-none", &empty) && empty.isEmpty();
        };
        const QByteArray one(32, '1'), two(32, '2');
        QVERIFY(check(one, QByteArray())); // Set
        QVERIFY(check(two, one)); // Changed
        settings.SetMainKey(QByteArray());
        QVERIFY(check(one, two)); // Changed while locked

        // One that macOS decrypts with the wrong key too, to something else
        const QString encrypted = "KKaGfSGH/vVFFmgHiz404kJN1aei5yqd0eUpUEAmvN0=,Nmn4GL7OJZHb9aDICvH6+Q==";
        QCOMPARE(EncryptionUtils::DecryptStringWithKey(encrypted, one), secret);
        QCOMPARE(EncryptionUtils::DecryptStringWithKey(encrypted, two), QString());

        // With another key the passwords are unknown, not the encrypted text
        settings.SetVNCPassword("vm-lost", &secret);
        settings.SetMainKey(two);
        QString password;
        QVERIFY(!settings.GetVNCPassword("vm-lost", &password));
        for (const ConnectionProfile& saved : settings.LoadConnectionProfiles())
        {
            if (saved.GetHostname() == "key")
                QCOMPARE(saved.GetPassword(), QString());
        }
        settings.SetMainKey(one);
        QVERIFY(check(QByteArray(), one)); // Turned off
    }

    // ===== LEGACY-PASSWORDS BEGIN: remove before the first release =====
    void legacyPasswordsAreConvertedOnce()
    {
        SettingsManager& settings = SettingsManager::instance();
        const QByteArray legacyKey = "0a1b2c3d-0000-4000-8000-123456789abc";
        const auto legacy = [&legacyKey](const QString& text)
        {
            QByteArray bytes = text.toUtf8();
            for (int i = 0; i < bytes.size(); ++i)
                bytes[i] = static_cast<char>(bytes.at(i) ^ legacyKey.at(i % legacyKey.size()));
            return "enc:" + QString::fromLatin1(bytes.toBase64());
        };
        const QString secret = QString::fromUtf8("a l\xc3\xb6ng password, longer than the old key of 36 characters");
        settings.SetValue("Security/LocalKey", QString::fromLatin1(legacyKey));
        settings.SetValue("Connections/srv:443/hostname", "srv");
        settings.SetValue("Connections/srv:443/savePassword", true);
        settings.SetValue("Connections/srv:443/password", legacy(secret));
        settings.SetValue("Connection/ProxyUsername", legacy("proxy user"));
        settings.SetValue("Connection/ProxyPassword", legacy("proxy secret"));
        settings.SetValue("VNCPasswords/vm-old", legacy("vnc secret"));
        settings.SetValue("VNCPasswords/vm-none", "");
        settings.SetValue("Connections/srv:443/friendlyName", "enc:not a password");

        settings.Load();
        QCOMPARE(settings.LoadConnections().size(), 1);
        QCOMPARE(settings.LoadConnections().first().passwordHash, secret);
        QCOMPARE(settings.LoadConnections().first().friendlyName, QString("enc:not a password"));
        QCOMPARE(settings.GetConnectionProxyUsername(), QString("proxy user"));
        QCOMPARE(settings.GetConnectionProxyPassword(), QString("proxy secret"));
        QString password = "unchanged";
        QVERIFY(settings.GetVNCPassword("vm-old", &password));
        QCOMPARE(password, QString("vnc secret"));
        QVERIFY(settings.GetVNCPassword("vm-none", &password));
        QVERIFY(password.isEmpty());

        // Nothing of the old format is left, also after saving
        settings.Sync();
        QFile stored(settings.GetFileName());
        QVERIFY(stored.open(QIODevice::ReadOnly));
        const QByteArray content = stored.readAll();
        QVERIFY(!content.contains("LocalKey") && !content.contains(legacyKey));
        QCOMPARE(content.count("enc:"), 1);

        settings.RemoveConnection("srv:443");
        settings.SetConnectionProxyUsername(QString());
        settings.SetConnectionProxyPassword(QString());
        settings.SetVNCPassword("vm-old", nullptr);
        settings.SetVNCPassword("vm-none", nullptr);
    }
    // ===== LEGACY-PASSWORDS END =====

    void vncClientAnswersChallengeWithDes()
    {
        VncPair pair;
        QVERIFY(openVncPair(pair));
        VNCGraphicsClient vnc;
        QSignalSpy success(&vnc, &VNCGraphicsClient::connectionSuccess);
        QSignalSpy authFailed(&vnc, &VNCGraphicsClient::authenticationFailed);
        vnc.Connect(pair.clientSide, "secret");

        pair.serverSide->write("RFB 003.008\n");
        QCOMPARE(readFromClient(pair.serverSide, 12), QByteArray("RFB 003.008\n"));
        pair.serverSide->write(QByteArray::fromHex("0102")); // offers VNC authentication only
        QCOMPARE(readFromClient(pair.serverSide, 1), QByteArray::fromHex("02"));

        const QByteArray challenge = QByteArray::fromHex("00112233445566778899AABBCCDDEEFF");
        pair.serverSide->write(challenge);
        QCOMPARE(readFromClient(pair.serverSide, 16), VncDes::ChallengeResponse(challenge, "secret"));

        pair.serverSide->write(QByteArray::fromHex("00000000")); // OK
        QCOMPARE(readFromClient(pair.serverSide, 1), QByteArray::fromHex("01")); // ClientInit, shared
        pair.serverSide->write(serverInit());
        QTRY_COMPARE(success.count(), 1);
        QCOMPARE(authFailed.count(), 0);
    }

    void windowShortcutsGoToTheConsole_data()
    {
        QTest::addColumn<bool>("connected");
        QTest::newRow("connected") << true;
        QTest::newRow("no console") << false;
    }

    void windowShortcutsGoToTheConsole()
    {
        QFETCH(bool, connected);
        QWidget window;
        QAction quit;
        quit.setShortcut(QKeySequence("Ctrl+Q"));
        window.addAction(&quit);
        QSignalSpy triggered(&quit, &QAction::triggered);
        VNCGraphicsClient vnc(&window);
        vnc.setFocusPolicy(Qt::StrongFocus);
        VncPair pair;
        if (connected)
        {
            QVERIFY(openVncPair(pair));
            vnc.Connect(pair.clientSide, QString());
        }
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        vnc.setFocus();
        QVERIFY(vnc.hasFocus());

        // Ctrl+Q typed in the guest must not quit the program
        QTest::keyClick(&vnc, Qt::Key_Q, Qt::ControlModifier);
        QCOMPARE(triggered.count(), connected ? 0 : 1);
    }

    void wheelScrollsTheGuest()
    {
        VncPair pair;
        QVERIFY(openVncPair(pair));
        QWidget window;
        VNCGraphicsClient vnc(&window);
        QSignalSpy success(&vnc, &VNCGraphicsClient::connectionSuccess);
        vnc.Connect(pair.clientSide, QString());
        pair.serverSide->write("RFB 003.008\n");
        QCOMPARE(readFromClient(pair.serverSide, 12).size(), 12);
        pair.serverSide->write(QByteArray::fromHex("0101")); // offers no authentication
        QCOMPARE(readFromClient(pair.serverSide, 1), QByteArray::fromHex("01"));
        pair.serverSide->write(QByteArray::fromHex("00000000")); // OK
        QCOMPARE(readFromClient(pair.serverSide, 1), QByteArray::fromHex("01")); // ClientInit, shared
        pair.serverSide->write(serverInit());
        QTRY_COMPARE(success.count(), 1);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTest::qWait(100);
        pair.serverSide->readAll();

        const auto scroll = [&vnc, &pair](int delta)
        {
            const QPointF pos = vnc.rect().center();
            QWheelEvent event(pos, vnc.mapToGlobal(pos.toPoint()), QPoint(), QPoint(0, delta), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(&vnc, &event);
            QTest::qWait(50);
            QByteArray buttons;
            const QByteArray sent = pair.serverSide->readAll();
            for (int i = 0; i + 6 <= sent.size(); ++i)
            {
                if (sent.at(i) != 5)
                    continue;
                buttons.append(sent.at(i + 1));
                i += 5;
            }
            return buttons.toHex();
        };

        vnc.clearFocus();
        QCOMPARE(scroll(120), QByteArray()); // Not the console that is being used
        vnc.setFocus();
        QVERIFY(vnc.hasFocus());
        pair.serverSide->readAll();
        QCOMPARE(scroll(120), QByteArray("0800"));
        QCOMPARE(scroll(-240), QByteArray("10001000"));
        QCOMPARE(scroll(50), QByteArray()); // A touchpad
        QCOMPARE(scroll(50), QByteArray());
        QCOMPARE(scroll(50), QByteArray("0800"));
    }

    void consoleShortcutsAreNotSentToTheGuest()
    {
        VncPair pair;
        QVERIFY(openVncPair(pair));
        VNCGraphicsClient vnc;
        QSignalSpy success(&vnc, &VNCGraphicsClient::connectionSuccess);
        vnc.Connect(pair.clientSide, QString());
        pair.serverSide->write("RFB 003.003\n");
        QCOMPARE(readFromClient(pair.serverSide, 12), QByteArray("RFB 003.003\n"));
        pair.serverSide->write(QByteArray::fromHex("00000001")); // no authentication
        QCOMPARE(readFromClient(pair.serverSide, 1), QByteArray::fromHex("01"));
        pair.serverSide->write(serverInit());
        QTRY_COMPARE(success.count(), 1);

        const auto send = [&vnc](QEvent::Type type, Qt::Key key, bool repeat = false)
        {
            QKeyEvent event(type, key, Qt::NoModifier, QString(), repeat);
            QCoreApplication::sendEvent(&vnc, &event);
        };
        // KeyEvent messages: type 4, down, padding, keysym
        const auto pressesOf = [&pair](const QByteArray& keysym)
        {
            QTest::qWait(100);
            return pair.serverSide->readAll().count(QByteArray::fromHex("04010000") + keysym);
        };
        const QByteArray f12 = QByteArray::fromHex("0000ffc9");

        int calls = 0;
        std::unique_ptr<ConsoleKeyHandler> handler(new ConsoleKeyHandler);
        handler->addKeyHandler(ConsoleShortcutKey::F12, [&calls]() { ++calls; });
        vnc.SetKeyHandler(handler.get());
        send(QEvent::KeyPress, Qt::Key_F12);
        send(QEvent::KeyPress, Qt::Key_F12, true); // still held
        send(QEvent::KeyRelease, Qt::Key_F12);
        QCOMPARE(calls, 1);
        QCOMPARE(pressesOf(f12), 0);

        // A key that was down when the console lost the focus doesn't spoil the next shortcut
        send(QEvent::KeyPress, Qt::Key_Escape);
        QFocusEvent out(QEvent::FocusOut);
        QCoreApplication::sendEvent(&vnc, &out);
        send(QEvent::KeyPress, Qt::Key_F12);
        send(QEvent::KeyRelease, Qt::Key_F12);
        QCOMPARE(calls, 2);

        // Without shortcuts ("Send all keys to VM") the guest gets everything, also when the console tab is gone
        handler->clearHandlers();
        send(QEvent::KeyPress, Qt::Key_F12);
        send(QEvent::KeyRelease, Qt::Key_F12);
        handler.reset();
        send(QEvent::KeyPress, Qt::Key_F12);
        send(QEvent::KeyRelease, Qt::Key_F12);
        QCOMPARE(calls, 2);
        QCOMPARE(pressesOf(f12), 2);
    }

    void vncClientReportsWrongPassword()
    {
        VncPair pair;
        QVERIFY(openVncPair(pair));
        VNCGraphicsClient vnc;
        QSignalSpy authFailed(&vnc, &VNCGraphicsClient::authenticationFailed);
        QSignalSpy errors(&vnc, &VNCGraphicsClient::errorOccurred);
        vnc.Connect(pair.clientSide, "wrong");

        pair.serverSide->write("RFB 003.008\n");
        readFromClient(pair.serverSide, 12);
        pair.serverSide->write(QByteArray::fromHex("0102"));
        readFromClient(pair.serverSide, 1);
        pair.serverSide->write(QByteArray(16, 'x'));
        readFromClient(pair.serverSide, 16);

        // RFB 3.8: failed, with a reason
        pair.serverSide->write(QByteArray::fromHex("00000001") + QByteArray::fromHex("00000003") + "bad");
        QTRY_COMPARE(authFailed.count(), 1);
        QCOMPARE(authFailed.first().at(1).toString(), QString("bad"));
        QCOMPARE(errors.count(), 0);
    }

    void vncClientWaitsForSplitHandshake()
    {
        // RFB 3.3, no authentication, every byte arriving on its own
        VncPair pair;
        QVERIFY(openVncPair(pair));
        VNCGraphicsClient vnc;
        QSignalSpy success(&vnc, &VNCGraphicsClient::connectionSuccess);
        QSignalSpy errors(&vnc, &VNCGraphicsClient::errorOccurred);
        vnc.Connect(pair.clientSide, QString());

        auto dribble = [&pair](const QByteArray& data)
        {
            for (char byte : data)
            {
                pair.serverSide->write(&byte, 1);
                pair.serverSide->flush();
                QTest::qWait(2);
            }
        };

        dribble("RFB 003.003\n");
        QCOMPARE(readFromClient(pair.serverSide, 12), QByteArray("RFB 003.003\n"));
        dribble(QByteArray::fromHex("00000001")); // None
        QCOMPARE(readFromClient(pair.serverSide, 1), QByteArray::fromHex("01"));
        dribble(serverInit());
        QTRY_COMPARE(success.count(), 1);
        QCOMPARE(errors.count(), 0);
    }

    void cachedFolderIconDoesNotRecurse()
    {
        XenConnection connection;
        const QString ref = "/test-folder";
        connection.GetCache()->Update(XenObjectType::Folder, ref,
                                      QVariantMap{{"name_label", "test-folder"}});
        const auto folder = connection.GetCache()->ResolveObject(XenObjectType::Folder, ref);
        QVERIFY(folder);

        IconManager& icons = IconManager::instance();
        QVERIFY(!icons.GetIconForObject(folder).isNull());
        QVERIFY(!icons.GetIconForObject(&connection, XenObjectType::Folder, ref).isNull());
        QVERIFY(!icons.GetIconForObject(nullptr, XenObjectType::Folder, QString()).isNull());
    }

    void hiddenStorageHasItsOwnIcon()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::PBD, "OpaqueRef:pbd", QVariantMap{{"currently_attached", true}});
        const auto sr = [cache](const QString& ref, bool hidden)
        {
            cache->Update(XenObjectType::SR, ref, QVariantMap{{"uuid", ref}, {"type", "hiddentest"}, {"PBDs", QVariantList{"OpaqueRef:pbd"}},
                {"other_config", hidden ? QVariantMap{{"HideFromXenCenter", "true"}} : QVariantMap()}});
            return cache->ResolveObject(XenObjectType::SR, ref);
        };
        IconManager& icons = IconManager::instance();
        const QIcon hidden = icons.GetIconForObject(sr("OpaqueRef:hidden", true));
        const QIcon visible = icons.GetIconForObject(sr("OpaqueRef:visible", false));
        QVERIFY(hidden.cacheKey() != visible.cacheKey());
        QCOMPARE(icons.GetIconForObject(cache->ResolveObject(XenObjectType::SR, "OpaqueRef:hidden")).cacheKey(), hidden.cacheKey());
    }

    void cachedObjectWithoutIconDoesNotRecurse()
    {
        XenConnection connection;
        const QString ref = "OpaqueRef:test-vif";
        connection.GetCache()->Update(XenObjectType::VIF, ref, QVariantMap{{"device", "0"}});
        const auto vif = connection.GetCache()->ResolveObject(XenObjectType::VIF, ref);
        QVERIFY(vif);

        IconManager& icons = IconManager::instance();
        QVERIFY(icons.GetIconForObject(vif).isNull());
        QVERIFY(icons.GetIconForObject(&connection, XenObjectType::VIF, ref).isNull());
    }

    // C# VM.DefaultTemplate: the other_config:default_template marker's presence counts, not its value
    void defaultTemplateChecksMarkerPresence()
    {
        XenCache* cache = XenCache::GetDummy();
        const QString ref = "OpaqueRef:test-default-template";
        QSharedPointer<VM> vm(new VM(nullptr, ref));

        cache->Update(XenObjectType::VM, ref, QVariantMap{{"other_config", QVariantMap{{"default_template", "true"}}}});
        QCOMPARE(vm->IsDefaultTemplate(), true);

        cache->Update(XenObjectType::VM, ref, QVariantMap{{"other_config", QVariantMap{{"default_template", "false"}}}});
        QCOMPARE(vm->IsDefaultTemplate(), true);

        cache->Update(XenObjectType::VM, ref, QVariantMap{{"other_config", QVariantMap{}}});
        QCOMPARE(vm->IsDefaultTemplate(), false);
    }

    // Search editor (C# QueryElement)
    void nestedQueryRoundTrips()
    {
        QueryElement element;
        RecursiveXMOPropertyQuery query(PropertyNames::pool,
            new StringPropertyQuery(PropertyNames::uuid, "pool-uuid", StringPropertyQuery::MatchType::ExactMatch));
        element.SetQueryFilter(&query);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        std::unique_ptr<QueryFilter> back(element.GetQueryFilter());
        QVERIFY(back);
        QVERIFY(back->Equals(&query));
        QCOMPARE(subRows(&element), 1);
    }

    void groupKeepsPreviousConditionAndOffersAnother()
    {
        QueryElement element;
        choose(&element, "Name");
        element.findChildren<QLineEdit*>(QString(), Qt::FindDirectChildrenOnly).first()->setText("web");

        choose(&element, "All of the following:");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(subRows(&element), 2); // the Name condition and a "Select a filter..." row

        std::unique_ptr<QueryFilter> filter(element.GetQueryFilter());
        auto* group = dynamic_cast<GroupQuery*>(filter.get());
        QVERIFY(group);
        QCOMPARE(group->getSubQueries().size(), 2);
        auto* name = dynamic_cast<StringPropertyQuery*>(group->getSubQueries().first());
        QVERIFY(name);
        QCOMPARE(name->getQuery(), QString("web"));
        QVERIFY(dynamic_cast<DummyQuery*>(group->getSubQueries().last()));

        // Using the "Select a filter..." row adds a new one
        QueryElement* placeholder = element.findChildren<QueryElement*>(QString(), Qt::FindDirectChildrenOnly).last();
        choose(placeholder, "Description");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(subRows(&element), 3);

        // Removing a condition
        QueryElement* first = element.findChildren<QueryElement*>(QString(), Qt::FindDirectChildrenOnly).first();
        QPushButton* remove = first->findChild<QPushButton*>("removeButton", Qt::FindDirectChildrenOnly);
        QVERIFY(remove->isVisibleTo(first));
        remove->click();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(subRows(&element), 2);
    }

    void groupLoadsWithRows()
    {
        QueryElement element;
        GroupQuery query(GroupQuery::GroupQueryType::Or, {
            new StringPropertyQuery(PropertyNames::label, "a", StringPropertyQuery::MatchType::Contains),
            new RecursiveXMOListPropertyQuery(PropertyNames::vm,
                new StringPropertyQuery(PropertyNames::label, "db", StringPropertyQuery::MatchType::StartsWith))});
        element.SetQueryFilter(&query);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(subRows(&element), 3); // both conditions and a "Select a filter..." row

        std::unique_ptr<QueryFilter> back(element.GetQueryFilter());
        auto* group = dynamic_cast<GroupQuery*>(back.get());
        QVERIFY(group);
        QCOMPARE(group->getSubQueries().size(), 3);
        QVERIFY(group->getSubQueries().at(0)->Equals(query.getSubQueries().at(0)));
        QVERIFY(group->getSubQueries().at(1)->Equals(query.getSubQueries().at(1)));
    }

    void choosingNestedTypeGivesSubRow()
    {
        QueryElement element;
        choose(&element, "Pool");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(subRows(&element), 1);
        QueryElement* sub = element.findChildren<QueryElement*>(QString(), Qt::FindDirectChildrenOnly).first();
        QComboBox* subTypes = sub->findChildren<QComboBox*>(QString(), Qt::FindDirectChildrenOnly).first();
        // The sub-row offers only single conditions for pools, including picking one ("Is")
        QVERIFY(subTypes->findText("Is") >= 0);
        QVERIFY(subTypes->findText("All of the following:") < 0);
        QVERIFY(subTypes->findText("Pool") < 0);
        // The sub-row has no remove button of its own
        QVERIFY(!sub->findChild<QPushButton*>("removeButton", Qt::FindDirectChildrenOnly)->isVisibleTo(sub));

        std::unique_ptr<QueryFilter> filter(element.GetQueryFilter());
        auto* recursive = dynamic_cast<RecursiveXMOPropertyQuery*>(filter.get());
        QVERIFY(recursive);
        QVERIFY(dynamic_cast<DummyQuery*>(recursive->getSubQuery()));
    }



    void offersConditionsForWhatIsSearchedFor()
    {
        Searcher searcher;
        searcher.SetSearch(new Search(new Query(new QueryScope(ObjectTypes::VM), nullptr), nullptr, "vms"));
        QStringList items = offered(topElement(&searcher));
        QVERIFY(items.contains("Name"));
        QVERIFY(items.contains("Pool"));
        QVERIFY(items.contains("Server"));
        QVERIFY(!items.contains("Is")); // picking one object only inside a parent/child row

        searcher.SetSearch(new Search(new Query(new QueryScope(ObjectTypes::Pool), nullptr), nullptr, "pools"));
        items = offered(topElement(&searcher));
        QVERIFY(items.contains("Name"));
        QVERIFY(!items.contains("Pool"));   // constraining pools by their pool is pointless
        QVERIFY(!items.contains("Server")); // C# excludes pools from the Server relation
        QVERIFY(items.contains("VM"));
    }

    void changingSearchForDropsConditionsThatNoLongerApply()
    {
        Searcher searcher;
        GroupQuery* group = new GroupQuery(GroupQuery::GroupQueryType::And, {
            new StringPropertyQuery(PropertyNames::label, "a", StringPropertyQuery::MatchType::Contains),
            new RecursiveXMOPropertyQuery(PropertyNames::pool,
                new StringPropertyQuery(PropertyNames::uuid, "pool-uuid", StringPropertyQuery::MatchType::ExactMatch))});
        searcher.SetSearch(new Search(new Query(new QueryScope(ObjectTypes::VM), group), nullptr, "vms"));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        auto* searchFor = searcher.findChild<XenSearch::SearchFor*>();
        QVERIFY(searchFor);
        searchFor->SetQueryScope(new QueryScope(ObjectTypes::Pool));
        emit searchFor->QueryChanged();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        // The Pool condition went; the All of group with one condition left became that condition
        std::unique_ptr<QueryFilter> filter(topElement(&searcher)->GetQueryFilter());
        auto* name = dynamic_cast<StringPropertyQuery*>(filter.get());
        QVERIFY(name);
        QCOMPARE(name->getQuery(), QString("a"));
    }

    void tagConditionOffersTagsInUse()
    {
        XenConnection* connection = new XenConnection(nullptr);
        connection->GetCache()->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{
            {"name_label", "web"}, {"tags", QVariantList{"production", "web"}}});
        connection->GetCache()->Update(XenObjectType::SR, "OpaqueRef:sr", QVariantMap{
            {"name_label", "nfs"}, {"tags", QVariantList{"backup"}}});
        Xen::ConnectionsManager::instance()->AddConnection(connection);
        emit OtherConfigAndTagsWatcher::instance()->TagsChanged();

        QueryElement element;
        choose(&element, "Tags");
        QComboBox* values = element.findChildren<QComboBox*>(QString(), Qt::FindDirectChildrenOnly).at(2);
        QStringList tags;
        for (int i = 0; i < values->count(); ++i)
            tags << values->itemText(i);
        QCOMPARE(tags, QStringList({"backup", "production", "web"}));

        // The tag chosen in the list is the one searched for
        const auto shown = [&element]() { return std::unique_ptr<QueryFilter>(element.GetQueryFilter()); };
        QVERIFY(element.findChild<QLineEdit*>(QString(), Qt::FindDirectChildrenOnly)->isHidden());
        values->setCurrentIndex(1);
        TagQuery production("production");
        QVERIFY(production.Equals(shown().get()));
        QComboBox* match = element.findChildren<QComboBox*>(QString(), Qt::FindDirectChildrenOnly).at(1);
        match->setCurrentIndex(1);
        TagQuery notProduction("production", true);
        QVERIFY(notProduction.Equals(shown().get()));

        // Conditions of saved searches, one of them with a tag that nobody uses
        ListEmptyQuery empty(PropertyNames::tags, true), notEmpty(PropertyNames::tags, false);
        TagQuery gone("gone"), web("web");
        for (QueryFilter* filter : std::initializer_list<QueryFilter*>{&empty, &gone, &notEmpty, &web, &notProduction, &gone})
        {
            element.SetQueryFilter(filter);
            QVERIFY(filter->Equals(shown().get()));
            QCOMPARE(values->isHidden(), filter == &empty || filter == &notEmpty);
        }
        emit OtherConfigAndTagsWatcher::instance()->TagsChanged();
        QVERIFY(gone.Equals(shown().get()));

        Xen::ConnectionsManager::instance()->RemoveConnection(connection);
        delete connection;
    }

    // The value combo of a row (after the type and match type combos)
    static QComboBox* valueCombo(QueryElement* element)
    {
        return element->findChildren<QComboBox*>(QString(), Qt::FindDirectChildrenOnly).at(2);
    }

    static QStringList comboTexts(QComboBox* combo)
    {
        QStringList texts;
        for (int i = 0; i < combo->count(); ++i)
            texts << combo->itemText(i);
        return texts;
    }

    void operatingSystemConditionOffersSystemsInUse()
    {
        QueryElement element;
        choose(&element, "Operating System");
        QComboBox* values = valueCombo(&element);
        const auto shown = [&element]() { return std::unique_ptr<QueryFilter>(element.GetQueryFilter()); };

        // Filled while the condition is already open
        XenConnection* connection = new XenConnection(nullptr);
        Xen::ConnectionsManager::instance()->AddConnection(connection);
        XenCache* cache = connection->GetCache();
        cache->UpdateBulk(XenObjectType::VMGuestMetrics, QVariantMap{
            {"OpaqueRef:gm1", QVariantMap{{"os_version", QVariantMap{{"name", "Microsoft Windows 10 Pro|C:\\Windows"}}}}},
            {"OpaqueRef:gm2", QVariantMap{{"os_version", QVariantMap{{"name", "Debian 12"}}}}}});
        cache->UpdateBulk(XenObjectType::VM, QVariantMap{
            {"OpaqueRef:vm1", QVariantMap{{"name_label", "a"}, {"guest_metrics", "OpaqueRef:gm1"}}},
            {"OpaqueRef:vm2", QVariantMap{{"name_label", "b"}, {"guest_metrics", "OpaqueRef:gm2"}}},
            {"OpaqueRef:vm3", QVariantMap{{"name_label", "c"}, {"guest_metrics", XENOBJECT_NULL}}},
            {"OpaqueRef:template", QVariantMap{{"name_label", "d"}, {"is_a_template", true}}}});
        QTRY_COMPARE(comboTexts(values), QStringList({"Debian 12", "Windows 10 Pro", "Unknown"}));

        values->setCurrentIndex(1);
        ValuePropertyQuery windows(PropertyNames::os_name, "Windows 10 Pro", true);
        QVERIFY(windows.Equals(shown().get()));

        // The list grows when a VM reports its system, the choice stays
        cache->Update(XenObjectType::VMGuestMetrics, "OpaqueRef:gm2", QVariantMap{{"os_version", QVariantMap{{"name", "Alpine 3"}}}});
        QTRY_VERIFY(comboTexts(values).contains("Alpine 3"));
        QVERIFY(windows.Equals(shown().get()));

        // A saved condition for a system that no VM has
        ValuePropertyQuery gone(PropertyNames::os_name, "BeOS", false);
        element.SetQueryFilter(&gone);
        QVERIFY(gone.Equals(shown().get()));

        Xen::ConnectionsManager::instance()->RemoveConnection(connection);
        delete connection;
        QVERIFY(gone.Equals(shown().get()));
    }

    // C# group 2/5 types: not offered, but conditions of older saved searches load and save back
    void legacyObjectConditionsRoundTrip()
    {
        XenConnection* connection = new XenConnection(nullptr);
        XenCache* cache = connection->GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"uuid", "pool-uuid"}, {"name_label", "prod"},
                                                                         {"master", "OpaqueRef:h1"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:h1", QVariantMap{{"uuid", "h1-uuid"}, {"name_label", "h1"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:h2", QVariantMap{{"uuid", "h2-uuid"}, {"name_label", "h2"}});
        cache->Update(XenObjectType::Network, "OpaqueRef:net", QVariantMap{{"uuid", "net-uuid"}, {"name_label", "lan"},
                                                                           {"other_config", QVariantMap()}});
        Xen::ConnectionsManager::instance()->AddConnection(connection);

        {
            QueryElement element;
            XenModelObjectPropertyQuery pool(PropertyNames::pool, "pool-uuid", false);
            element.SetQueryFilter(&pool);
            QCOMPARE(valueCombo(&element)->currentText(), QString("prod"));
            std::unique_ptr<QueryFilter> back(element.GetQueryFilter());
            QVERIFY(back && back->Equals(&pool));
        }
        {
            QueryElement element;
            XenModelObjectListContainsQuery host(PropertyNames::host, "h2-uuid", true);
            element.SetQueryFilter(&host);
            QCOMPARE(comboTexts(valueCombo(&element)), QStringList({"h1", "h2"}));
            QCOMPARE(valueCombo(&element)->currentText(), QString("h2"));
            std::unique_ptr<QueryFilter> back(element.GetQueryFilter());
            QVERIFY(back && back->Equals(&host));
        }
        {
            QueryElement element;
            XenModelObjectListContainsQuery network(PropertyNames::networks, "net-uuid", false);
            element.SetQueryFilter(&network);
            std::unique_ptr<QueryFilter> back(element.GetQueryFilter());
            QVERIFY(back && back->Equals(&network));

            XenModelObjectListContainsNameQuery name(PropertyNames::networks, "la", StringPropertyQuery::MatchType::StartsWith);
            element.SetQueryFilter(&name);
            back.reset(element.GetQueryFilter());
            QVERIFY(back && back->Equals(&name));
        }

        Xen::ConnectionsManager::instance()->RemoveConnection(connection);
        delete connection;
    }

    void diskConditionsListRealVmsWithDisks()
    {
        XenConnection* connection = new XenConnection(nullptr);
        XenCache* cache = connection->GetCache();
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"uuid", "vm-uuid"}, {"name_label", "web"},
                                                                     {"VBDs", QVariantList{"OpaqueRef:vbd"}}});
        cache->Update(XenObjectType::VM, "OpaqueRef:empty", QVariantMap{{"uuid", "e-uuid"}, {"name_label", "nodisk"},
                                                                        {"VBDs", QVariantList()}});
        cache->Update(XenObjectType::VM, "OpaqueRef:tpl", QVariantMap{{"uuid", "t-uuid"}, {"name_label", "tpl"},
                                                                      {"is_a_template", true}, {"VBDs", QVariantList{"OpaqueRef:vbd2"}}});
        Xen::ConnectionsManager::instance()->AddConnection(connection);

        QueryElement element;
        XenModelObjectListContainsQuery attached(PropertyNames::vm, "vm-uuid", true);
        element.SetQueryFilter(&attached);
        QCOMPARE(comboTexts(valueCombo(&element)), QStringList({"web"}));
        std::unique_ptr<QueryFilter> back(element.GetQueryFilter());
        QVERIFY(back && back->Equals(&attached));

        Xen::ConnectionsManager::instance()->RemoveConnection(connection);
        delete connection;
    }

    // C# LongQueryType
    void memoryConditionUsesCsharpMatchTypes()
    {
        QueryElement element;
        NumericQuery query(PropertyNames::memory, 512 * 1024 * 1024LL, NumericQuery::ComparisonType::GreaterThan);
        element.SetQueryFilter(&query);

        QComboBox* matchType = element.findChildren<QComboBox*>(QString(), Qt::FindDirectChildrenOnly).at(1);
        QCOMPARE(comboTexts(matchType), QStringList({"bigger than", "smaller than", "is exactly"}));
        QCOMPARE(matchType->currentText(), QString("bigger than"));
        QCOMPARE(element.getNumericValue(), qint64(512));

        std::unique_ptr<QueryFilter> back(element.GetQueryFilter());
        QVERIFY(back && back->Equals(&query));
    }

    // C# NRPEEditPage.IsAllowHostsValid and the CheckGroup classes
    void nrpeValidationMatchesCsharp()
    {
        QVERIFY(!NRPEEditPage::AllowHostsError("").isEmpty());
        QVERIFY(NRPEEditPage::AllowHostsError("192.168.1.1, test.domain.com,10.0.0.0/8").isEmpty());
        // 192.168.1.300 still passes, as a domain name, under C#'s regexes; this doesn't
        QVERIFY(!NRPEEditPage::AllowHostsError("nagios server").isEmpty());
        QVERIFY(!NRPEEditPage::AllowHostsError("10.0.0.1, 10.0.0.1").isEmpty());

        using Kind = NRPEEditPage::CheckKind;
        QString w, c;
        QVERIFY(NRPEEditPage::CheckThresholds(Kind::Usage, "80", "90", &w, &c));
        QVERIFY(!NRPEEditPage::CheckThresholds(Kind::Usage, "90", "80", &w, &c));
        QVERIFY(!w.isEmpty());
        QVERIFY(!NRPEEditPage::CheckThresholds(Kind::Usage, "", "90", &w, &c));
        QVERIFY(!NRPEEditPage::CheckThresholds(Kind::Usage, "80", "101", &w, &c));
        QVERIFY(!c.isEmpty());

        // Free space: warning must be above critical
        QVERIFY(NRPEEditPage::CheckThresholds(Kind::Free, "20", "10", &w, &c));
        QVERIFY(!NRPEEditPage::CheckThresholds(Kind::Free, "10", "20", &w, &c));

        // Dom0 load: three numbers each, no range limit, warning at most critical
        QVERIFY(NRPEEditPage::CheckThresholds(Kind::Dom0Load, "2.7,2.6,2.5", "3.2,3.1,3", &w, &c));
        QVERIFY(NRPEEditPage::CheckThresholds(Kind::Dom0Load, "3,3,3", "3,3,3", &w, &c));
        QVERIFY(!NRPEEditPage::CheckThresholds(Kind::Dom0Load, "4,3,3", "3,3,3", &w, &c));
        QVERIFY(!NRPEEditPage::CheckThresholds(Kind::Dom0Load, "3,3", "3,3,3", &w, &c));
    }

    // C# ClusteringEditPage: management networks only, nothing preselected, the box follows the choice
    void adTabShowsEachStateWithoutCrashing()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"name_label", "lab"}, {"master", "OpaqueRef:coord"}});
        cache->Update(XenObjectType::Host, "OpaqueRef:coord", QVariantMap{{"name_label", "coord"}, {"external_auth_type", ""}});
        QSharedPointer<Pool> pool = cache->ResolveObject<Pool>(XenObjectType::Pool, "OpaqueRef:pool");

        AdTabPage tab;
        auto* stack = tab.findChild<QStackedWidget*>("listStack");
        auto* table = tab.findChild<QTableWidget*>("tableSubjects");
        auto* joinLeave = tab.findChild<QPushButton*>("buttonJoinLeave");
        QVERIFY(stack && table && joinLeave);

        // No AD: the list is replaced by "Active Directory is disabled", Join is offered
        tab.SetObject(pool);
        QCOMPARE(stack->currentWidget()->objectName(), QString("pageDisabled"));
        QCOMPARE(joinLeave->text(), QString("&Join Domain..."));
        QVERIFY(joinLeave->isEnabled());

        // AD enabled, with a user, a group and a subject with odd data (no other_config, a
        // role ref that doesn't resolve)
        cache->Update(XenObjectType::Role, "OpaqueRef:pa", QVariantMap{{"name_label", "pool-admin"}, {"subroles", QVariantList{"OpaqueRef:x"}}});
        cache->Update(XenObjectType::Subject, "OpaqueRef:u", QVariantMap{{"subject_identifier", "S-1"}, {"roles", QVariantList{"OpaqueRef:pa"}},
            {"other_config", QVariantMap{{"subject-name", "CORP\\alice"}, {"subject-displayname", "Alice"}, {"subject-is-group", "false"}}}});
        cache->Update(XenObjectType::Subject, "OpaqueRef:g", QVariantMap{{"subject_identifier", "S-2"},
            {"other_config", QVariantMap{{"subject-name", "CORP\\admins"}, {"subject-is-group", "true"}}}});
        cache->Update(XenObjectType::Subject, "OpaqueRef:odd", QVariantMap{{"roles", QVariantList{"OpaqueRef:gone"}}});
        cache->Update(XenObjectType::Host, "OpaqueRef:coord", QVariantMap{{"name_label", "coord"}, {"external_auth_type", "AD"},
                                                                         {"external_auth_service_name", "corp.example"}});
        tab.SetObject(QSharedPointer<XenObject>());
        tab.SetObject(pool);
        QCOMPARE(stack->currentWidget()->objectName(), QString("pageSubjects"));
        QCOMPARE(joinLeave->text(), QString("L&eave Domain..."));
        QCOMPARE(table->rowCount(), 4);
        // The local root account is first, expanded when the list appears
        QVERIFY(table->item(0, 2)->text().startsWith("Local root account"));
        QVERIFY(table->item(0, 2)->text().contains("(Always granted access)"));

        // The root row can't be changed, removed or logged out
        table->selectRow(0);
        QVERIFY(!tab.findChild<QPushButton*>("buttonRemove")->isEnabled());
        QVERIFY(!tab.findChild<QPushButton*>("buttonChangeRoles")->isEnabled());
        QVERIFY(tab.findChild<QPushButton*>("buttonAdd")->isEnabled());

        // Reversed sort: the root row stays on top
        table->sortItems(2, Qt::DescendingOrder);
        QVERIFY(table->item(0, 2)->text().startsWith("Local root account"));
        bool foundAlice = false;
        for (int row = 0; row < table->rowCount(); ++row)
        {
            if (table->item(row, 2)->text() == "Alice")
            {
                foundAlice = true;
                QCOMPARE(table->item(row, 3)->text(), QString("Pool Admin"));
            }
        }
        QVERIFY(foundAlice);

        // Expanding every row, the odd one included
        for (int row = 1; row < table->rowCount(); ++row)
            emit table->cellClicked(row, 0);

        // No coordinator: waiting, nothing to click
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"name_label", "lab"}, {"master", "OpaqueRef:missing"}});
        tab.SetObject(QSharedPointer<XenObject>());
        tab.SetObject(pool);
        QCOMPARE(stack->currentWidget()->objectName(), QString("pageDisabled"));
        QVERIFY(!joinLeave->isEnabled());
    }

    void addUsersSplitsNamesLikeCsharp()
    {
        QCOMPARE(ResolvingSubjectsDialog::SplitNames(" alice, CORP\\bob;alice ;; carol "),
                 QStringList({"alice", "CORP\\bob", "carol"}));
        QVERIFY(ResolvingSubjectsDialog::SplitNames(" , ; ").isEmpty());
    }

    void roleDialogStartsFromSharedRole()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        // Parent roles have subroles; the dialog lists them highest rank first
        cache->Update(XenObjectType::Role, "OpaqueRef:ro", QVariantMap{{"name_label", "read-only"}, {"subroles", QVariantList{"OpaqueRef:x"}}});
        cache->Update(XenObjectType::Role, "OpaqueRef:pa", QVariantMap{{"name_label", "pool-admin"}, {"subroles", QVariantList{"OpaqueRef:x"}}});
        cache->Update(XenObjectType::Role, "OpaqueRef:x", QVariantMap{{"name_label", "vm.start"}, {"subroles", QVariantList()}});
        cache->Update(XenObjectType::Subject, "OpaqueRef:a", QVariantMap{{"roles", QVariantList{"OpaqueRef:ro"}}, {"other_config", QVariantMap{{"subject-name", "a"}}}});
        cache->Update(XenObjectType::Subject, "OpaqueRef:b", QVariantMap{{"roles", QVariantList{"OpaqueRef:pa"}}, {"other_config", QVariantMap{{"subject-name", "b"}}}});
        auto subject = [cache](const QString& ref) { return cache->ResolveObject<Subject>(XenObjectType::Subject, ref); };

        // One user: their role is checked, nothing to save yet
        RoleSelectionDialog single(&connection, {subject("OpaqueRef:a")});
        auto* table = single.findChild<QTableWidget*>("tableRoles");
        auto* save = single.findChild<QPushButton*>("buttonSave");
        QVERIFY(table && save);
        QCOMPARE(table->rowCount(), 2);
        QCOMPARE(table->item(0, 1)->text(), QString("Pool Admin"));
        QCOMPARE(table->item(1, 0)->checkState(), Qt::Checked);
        QVERIFY(!save->isEnabled());
        QCOMPARE(single.SelectedRoleRefs(), QStringList({"OpaqueRef:ro"}));

        // Two users with different roles: both partly checked; choosing one enables Save
        RoleSelectionDialog mixed(&connection, {subject("OpaqueRef:a"), subject("OpaqueRef:b")});
        table = mixed.findChild<QTableWidget*>("tableRoles");
        save = mixed.findChild<QPushButton*>("buttonSave");
        QCOMPARE(table->item(0, 0)->checkState(), Qt::PartiallyChecked);
        QCOMPARE(table->item(1, 0)->checkState(), Qt::PartiallyChecked);
        QVERIFY(mixed.SelectedRoleRefs().isEmpty());
        emit table->cellClicked(1, 0);
        QVERIFY(save->isEnabled());
        QCOMPARE(mixed.SelectedRoleRefs(), QStringList({"OpaqueRef:ro"}));
    }

    void vmGroupPageEditsScheduleMembers()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"name_label", "pool"}});
        cache->Update(XenObjectType::VMSS, "OpaqueRef:daily", QVariantMap{{"name_label", "daily"}, {"VMs", QVariantList{"OpaqueRef:a"}}});
        cache->Update(XenObjectType::VM, "OpaqueRef:a", QVariantMap{{"name_label", "a"}, {"snapshot_schedule", "OpaqueRef:daily"}, {"power_state", "Halted"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:b", QVariantMap{{"name_label", "b"}, {"snapshot_schedule", "OpaqueRef:NULL"}, {"power_state", "Halted"}});

        // C# NewVMGroupVMsPage<VMSS>: members start checked, the column shows each VM's schedule
        VMGroupVMsPage page(VMGroup::Kind::VMSS);
        page.SetXenObject(cache->ResolveObject<VMSS>(XenObjectType::VMSS, "OpaqueRef:daily"), QVariantMap(), QVariantMap());
        auto* table = page.findChild<QTableWidget*>("tableVMs");
        QVERIFY(table);
        QCOMPARE(table->rowCount(), 2);
        QCOMPARE(table->horizontalHeaderItem(3)->text(), QString("Current schedule"));
        QCOMPARE(page.SelectedVMRefs(), QStringList({"OpaqueRef:a"}));
        QVERIFY(!page.HasChanged());

        for (int row = 0; row < table->rowCount(); ++row)
        {
            if (table->item(row, 1)->text() == "b")
            {
                QCOMPARE(table->item(row, 3)->text(), QString("<None>"));
                table->item(row, 0)->setCheckState(Qt::Checked);
            }
        }
        QVERIFY(page.HasChanged());
        QCOMPARE(page.SelectedVMRefs(), QStringList({"OpaqueRef:a", "OpaqueRef:b"}));
        std::unique_ptr<AsyncOperation> action(page.SaveSettings());
        QVERIFY(action);
    }

    void selectingAllVMsOfAGroupSkipsNone()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"name_label", "pool"}});
        cache->Update(XenObjectType::VMSS, "OpaqueRef:daily", QVariantMap{{"name_label", "daily"}});
        for (int i = 0; i < 10; ++i)
            cache->Update(XenObjectType::VM, QString("OpaqueRef:%1").arg(i), QVariantMap{{"name_label", QString("vm%1").arg(i)}, {"power_state", "Halted"}});

        for (Qt::SortOrder order : {Qt::AscendingOrder, Qt::DescendingOrder})
        {
            VMGroupVMsPage page(VMGroup::Kind::VMSS);
            page.SetXenObject(cache->ResolveObject<VMSS>(XenObjectType::VMSS, "OpaqueRef:daily"), QVariantMap(), QVariantMap());
            auto* table = page.findChild<QTableWidget*>("tableVMs");
            QVERIFY(table);
            table->sortItems(0, order);
            page.findChild<QPushButton*>("buttonSelectAll")->click();
            QCOMPARE(page.SelectedVMRefs().size(), 10);
            page.findChild<QPushButton*>("buttonClearAll")->click();
            QCOMPARE(page.SelectedVMRefs().size(), 0);
            QVERIFY(table->isSortingEnabled());
        }
    }

    void scheduleTypePageKeepsOldQuiesceUntilChanged()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::VMSS, "OpaqueRef:q", QVariantMap{{"name_label", "q"}, {"type", "snapshot_with_quiesce"}});

        PolicySnapshotTypePage page;
        page.SetXenObject(cache->ResolveObject<VMSS>(XenObjectType::VMSS, "OpaqueRef:q"), QVariantMap(), QVariantMap());
        QCOMPARE(page.BackupType(), QString("snapshot_with_quiesce"));
        QVERIFY(!page.HasChanged());

        // Choosing a type replaces it
        auto* memory = page.findChild<QRadioButton*>("radioButtonDiskAndMemory");
        QVERIFY(memory);
        memory->click();
        QCOMPARE(page.BackupType(), QString("checkpoint"));
        QVERIFY(page.HasChanged());
        QCOMPARE(page.GetModifiedObjectData().value("type").toString(), QString("checkpoint"));
    }

    void vAppStartOrderPageTracksEdits()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"name_label", "pool"}});
        cache->Update(XenObjectType::VM, "OpaqueRef:a", QVariantMap{{"name_label", "a"}, {"order", 0}, {"start_delay", 0}});
        cache->Update(XenObjectType::VM, "OpaqueRef:b", QVariantMap{{"name_label", "b"}, {"order", 1}, {"start_delay", 30}});
        cache->Update(XenObjectType::VMAppliance, "OpaqueRef:app", QVariantMap{{"name_label", "app"}, {"VMs", QVariantList{"OpaqueRef:a", "OpaqueRef:b"}}});

        VMApplianceStartOrderPage page;
        page.SetXenObject(cache->ResolveObject<VMAppliance>(XenObjectType::VMAppliance, "OpaqueRef:app"), QVariantMap(), QVariantMap());
        auto* table = page.findChild<QTableWidget*>("tableVMs");
        auto* order = page.findChild<QSpinBox*>("spinOrder");
        auto* delay = page.findChild<QSpinBox*>("spinStartDelay");
        QVERIFY(table && order && delay);
        QCOMPARE(table->rowCount(), 2);
        QVERIFY(!page.HasChanged());
        QVERIFY(page.ChangedSettings().isEmpty());

        // Both rows selected: differing values leave the boxes blank; setting one applies to both
        table->selectAll();
        QCOMPARE(order->value(), -1);
        order->setValue(5);
        QVERIFY(page.HasChanged());
        const QMap<QString, QVariantMap> changed = page.ChangedSettings();
        QCOMPARE(changed.size(), 2);
        QCOMPARE(changed.value("OpaqueRef:a").value("order").toLongLong(), 5LL);
        QCOMPARE(changed.value("OpaqueRef:b").value("start_delay").toLongLong(), 30LL);

        // C# SetSelectedVMs: edits survive for VMs still listed
        page.SetSelectedVMs({cache->ResolveObject<VM>(XenObjectType::VM, "OpaqueRef:a")});
        QCOMPARE(page.ChangedSettings().size(), 1);
        QCOMPARE(page.ChangedSettings().value("OpaqueRef:a").value("order").toLongLong(), 5LL);
    }

    void clusteringPageOffersManagementNetworks()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"name_label", "pool"}, {"ha_enabled", false}, {"is_psr_pending", false}});
        cache->Update(XenObjectType::Host, "OpaqueRef:host", QVariantMap{{"name_label", "host"}});
        cache->Update(XenObjectType::Network, "OpaqueRef:mgmt", QVariantMap{{"name_label", "Pool-wide network"}, {"other_config", QVariantMap()}});
        cache->Update(XenObjectType::Network, "OpaqueRef:storage", QVariantMap{{"name_label", "Storage"}, {"other_config", QVariantMap()}});
        cache->Update(XenObjectType::Network, "OpaqueRef:guest", QVariantMap{{"name_label", "Guests"}, {"other_config", QVariantMap()}});
        cache->Update(XenObjectType::PIF, "OpaqueRef:pif1", QVariantMap{{"network", "OpaqueRef:mgmt"}, {"management", true}, {"ip_configuration_mode", "DHCP"}});
        cache->Update(XenObjectType::PIF, "OpaqueRef:pif2", QVariantMap{{"network", "OpaqueRef:storage"}, {"management", false}, {"ip_configuration_mode", "Static"}, {"IP", "10.0.0.2"}, {"other_config", QVariantMap()}});
        cache->Update(XenObjectType::PIF, "OpaqueRef:pif3", QVariantMap{{"network", "OpaqueRef:guest"}, {"management", false}, {"ip_configuration_mode", "None"}});

        QSharedPointer<Pool> pool = cache->ResolveObject<Pool>(XenObjectType::Pool, "OpaqueRef:pool");
        ClusteringEditPage page;
        page.SetConnection(&connection);
        page.SetXenObject(pool, QVariantMap(), QVariantMap());

        auto* combo = page.findChild<QComboBox*>("comboBoxNetwork");
        auto* enable = page.findChild<QCheckBox*>("CheckBoxEnableClustering");
        QVERIFY(combo && enable);
        QStringList names;
        for (int i = 0; i < combo->count(); ++i)
            names << combo->itemText(i);
        QVERIFY(names.contains("Pool-wide network (management)"));
        QVERIFY(!names.contains("Guests"));
        QCOMPARE(combo->currentIndex(), -1);
        QVERIFY(!enable->isChecked());
        QVERIFY(!page.HasChanged());

        // Ticking without a network can't be saved; choosing one ticks the box
        enable->setChecked(true);
        QVERIFY(!page.IsValidToSave());
        enable->setChecked(false);
        combo->setCurrentIndex(0);
        QVERIFY(enable->isChecked());
        QVERIFY(page.IsValidToSave());
        QVERIFY(page.HasChanged());

        // HA blocks enabling
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"name_label", "pool"}, {"ha_enabled", true}, {"is_psr_pending", false}});
        ClusteringEditPage haPage;
        haPage.SetXenObject(pool, QVariantMap(), QVariantMap());
        QVERIFY(!haPage.findChild<QCheckBox*>("CheckBoxEnableClustering")->isEnabled());
    }

    // C# FolderListItem.CalcSizeAndTrunc / AllowSearch.AllButLast
    void folderNavigatorTruncatesAndSearchesParents()
    {
        FolderNavigator navigator;
        navigator.resize(2000, 24);
        navigator.SetFolder("/alpha/beta/gamma");
        QSignalSpy clicked(&navigator, &FolderNavigator::folderClicked);

        const QFontMetrics fm(navigator.font());
        QTest::mouseClick(&navigator, Qt::LeftButton, Qt::NoModifier, QPoint(3 + fm.horizontalAdvance("alpha") / 2, 2 + fm.height() / 2));
        QCOMPARE(clicked.count(), 1);
        QCOMPARE(clicked.first().first().toString(), QString("/alpha"));

        // The last component is where we are: not a link
        QTest::mouseClick(&navigator, Qt::LeftButton, Qt::NoModifier, QPoint(navigator.sizeHint().width() - 3, 2 + fm.height() / 2));
        QCOMPARE(clicked.count(), 1);

        // Too narrow: leading components become an ellipsis, the rest still fits
        navigator.resize(navigator.sizeHint().width() - fm.horizontalAdvance("alpha"), 24);
        QTest::mouseClick(&navigator, Qt::LeftButton, Qt::NoModifier, QPoint(3 + fm.horizontalAdvance(QChar(0x2026)) / 2, 2 + fm.height() / 2));
        QCOMPARE(clicked.count(), 1);
    }

    static QStringList addGroupOffers(GroupingControl* control)
    {
        DropDownButton* add = nullptr;
        for (DropDownButton* button : control->findChildren<DropDownButton*>())
            if (button->text() == "Add Group")
                add = button;
        emit add->GetMenu()->aboutToShow();
        QStringList offers;
        for (QAction* action : add->GetMenu()->actions())
            if (!action->isSeparator())
                offers << action->text();
        return offers;
    }

    static QStringList groupButtons(GroupingControl* control)
    {
        QStringList texts;
        for (DropDownButton* button : control->findChildren<DropDownButton*>())
            if (button->text() != "Add Group" && button->isVisibleTo(control))
                texts << button->text();
        return texts;
    }

    void groupingControlRoundTripsAndFollowsSearchFor()
    {
        Searcher searcher;
        GroupingControl* control = searcher.findChild<GroupingControl*>();
        QVERIFY(control);

        // C#: grouped by pool to start with
        std::unique_ptr<Grouping> initial(control->GetGrouping());
        QVERIFY(dynamic_cast<PoolGrouping*>(initial.get()));

        // A chain shows as buttons and comes back the same
        searcher.SetSearch(new Search(new Query(new QueryScope(ObjectTypes::VM), nullptr), nullptr, "vms"));
        PropertyGrouping* byOs = new PropertyGrouping(PropertyNames::os_name);
        PoolGrouping chain(new HostGrouping(byOs));
        control->SetGrouping(&chain);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(groupButtons(control), QStringList({"Pool", "Server", "Operating System"}));
        std::unique_ptr<Grouping> back(control->GetGrouping());
        QVERIFY(dynamic_cast<PoolGrouping*>(back.get()));
        QVERIFY(dynamic_cast<HostGrouping*>(back->subgrouping()));
        auto* os = dynamic_cast<PropertyGrouping*>(back->subgrouping()->subgrouping());
        QVERIFY(os);
        QCOMPARE(os->property(), PropertyNames::os_name);

        // Offers depend on what is searched for, and exclude groupings in use
        QStringList offers = addGroupOffers(control);
        QVERIFY(offers.contains("Power State"));
        QVERIFY(offers.contains("Network"));
        QVERIFY(!offers.contains("Pool"));
        QVERIFY(!offers.contains("Operating System"));

        auto* searchFor = searcher.findChild<XenSearch::SearchFor*>();
        searchFor->SetQueryScope(new QueryScope(ObjectTypes::Pool));
        emit searchFor->QueryChanged();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        // Groupings that do not apply to pools are dropped
        QVERIFY(!groupButtons(control).contains("Operating System"));
        QVERIFY(!addGroupOffers(control).contains("Power State"));

        // Searching for folders groups by folder
        searchFor->SetQueryScope(new QueryScope(ObjectTypes::Folder));
        emit searchFor->QueryChanged();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(groupButtons(control), QStringList({"Folder"}));
    }

    void pickerListsObjectsAndSelectsByUuid()
    {
        ResourceSelectButton picker;
        // A heading that is not an object adds no item but its contents are still added
        IAcceptGroups* adapter = picker.Add(nullptr, QVariant("Servers"), QString(), QVariantMap(), 0, nullptr);
        QCOMPARE(adapter, static_cast<IAcceptGroups*>(&picker));
        adapter->Add(nullptr, QVariant("OpaqueRef:p"), "pool", QVariantMap{{"name_label", "Prod"}, {"uuid", "pool-uuid"}}, 1, nullptr);
        adapter->Add(nullptr, QVariant("OpaqueRef:q"), "pool", QVariantMap{{"name_label", "Dev"}, {"uuid", "dev-uuid"}}, 1, nullptr);
        QCOMPARE(picker.GetMenu()->actions().size(), 2);

        QSignalSpy spy(&picker, &ResourceSelectButton::itemSelected);
        picker.GetMenu()->actions().at(1)->trigger();
        QCOMPARE(spy.count(), 1);
        QCOMPARE(picker.selectedRef(), QString("OpaqueRef:q"));
        QCOMPARE(picker.selectedUuid(), QString("dev-uuid"));
        QCOMPARE(picker.text(), QString("Dev"));

        picker.setSelectedUuid("pool-uuid");
        QCOMPARE(picker.selectedRef(), QString("OpaqueRef:p"));
        QCOMPARE(picker.text(), QString("Prod"));
    }

    void saveSearchDialogNeedsNameAndConnectedPool()
    {
        // No connected pool to save on (C# CA-40307): Save stays disabled whatever the name
        SaveSearchDialog dialog("  My search  ");
        QDialogButtonBox* buttons = dialog.findChild<QDialogButtonBox*>();
        QVERIFY(buttons);
        QCOMPARE(dialog.GetName(), QString("My search"));
        QVERIFY(!dialog.GetConnection());
        QVERIFY(!buttons->button(QDialogButtonBox::Save)->isEnabled());

        // With somewhere to save, only a blank name keeps it disabled
        QComboBox* location = dialog.findChild<QComboBox*>("locationCombo");
        QVERIFY(location);
        location->addItem("Pool", QVariant::fromValue(quintptr(0)));
        QLineEdit* name = dialog.findChild<QLineEdit*>("nameEdit");
        name->setText("Other");
        QVERIFY(buttons->button(QDialogButtonBox::Save)->isEnabled());
        name->setText("   ");
        QVERIFY(!buttons->button(QDialogButtonBox::Save)->isEnabled());
    }

    void newCustomFieldDialogRejectsBlankAndDuplicateNames()
    {
        NewCustomFieldDialog dialog(nullptr);
        dialog.SetExistingFields({CustomFieldDefinition("Owner", CustomFieldDefinition::Type::String)});
        QPushButton* ok = dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
        QLineEdit* name = dialog.findChild<QLineEdit*>("nameLineEdit");
        QLabel* duplicate = dialog.findChild<QLabel*>("duplicateLabel");
        QComboBox* type = dialog.findChild<QComboBox*>("typeComboBox");
        QVERIFY(ok && name && duplicate && type);

        QVERIFY(!ok->isEnabled());
        name->setText(" Owner ");
        QVERIFY(!ok->isEnabled());
        QVERIFY(!duplicate->isHidden());
        name->setText("  Expires ");
        type->setCurrentIndex(1);
        QVERIFY(ok->isEnabled());
        QVERIFY(duplicate->isHidden());
        QCOMPARE(dialog.GetDefinition(), CustomFieldDefinition("Expires", CustomFieldDefinition::Type::Date));
    }

    void customFieldsPageShowsPoolDefinitions()
    {
        const CustomFieldDefinition owner("Owner", CustomFieldDefinition::Type::String);
        const CustomFieldDefinition expires("Expires", CustomFieldDefinition::Type::Date);
        CustomFieldsDisplayPage page;
        page.SetXenObject(QSharedPointer<XenObject>(),
                          QVariantMap{{"other_config", QVariantMap{{"XenCenter.CustomFields.Owner", "alice"},
                                                                   {"XenCenter.CustomFields.Stale", "x"}}}},
                          QVariantMap());

        // One row per definition, whatever other keys the object has
        auto textEditors = [&page]()
        {
            QList<QLineEdit*> editors;
            for (QLineEdit* edit : page.findChildren<QLineEdit*>())
            {
                if (!qobject_cast<QDateTimeEdit*>(edit->parentWidget()))
                    editors.append(edit);
            }
            return editors;
        };
        page.SetDefinitions({owner, expires}, true);
        QList<QLineEdit*> texts = textEditors();
        QCOMPARE(texts.size(), 1);
        QCOMPARE(texts.first()->text(), QString("alice"));
        QCOMPARE(page.findChildren<QDateTimeEdit*>().size(), 1);
        QCOMPARE(page.GetSubText(), QString("Owner: alice"));
        QVERIFY(!page.HasChanged());

        texts.first()->setText("bob");
        QVERIFY(page.HasChanged());
        texts.first()->setText("alice");
        QVERIFY(!page.HasChanged());
        page.findChild<QCheckBox*>()->setChecked(true); // give Expires a value
        QVERIFY(page.HasChanged());

        // A field deleted from the pool loses its row
        page.SetDefinitions({expires}, false);
        QVERIFY(textEditors().isEmpty());
        QCOMPARE(page.findChildren<QDateTimeEdit*>().size(), 1);
    }

    void progressDialogStaysOpenToShowAnError()
    {
        const auto fail = [](DelegatedAsyncOperation*) { throw std::runtime_error("The server refused"); };
        // Runs exec(), and once the operation has ended says what the user sees and presses Close
        const auto run = [](AsyncOperation* operation, bool deleteWhenFailed)
        {
            if (deleteWhenFailed)
                connect(operation, &AsyncOperation::failed, operation, &QObject::deleteLater);
            const QPointer<AsyncOperation> guard(operation);
            ActionProgressDialog dialog(operation);
            QString shown;
            QTimer::singleShot(400, &dialog, [&]()
            {
                auto* close = dialog.findChild<QPushButton*>("closeButton");
                auto* error = dialog.findChild<QLabel*>("exceptionLabel");
                if (dialog.isVisible() && close->isVisible() && error->isVisible())
                    shown = error->text();
                if (deleteWhenFailed && guard)
                    shown = "not deleted";
                close->click();
            });
            const int result = dialog.exec();
            delete guard.data();
            return qMakePair(result, shown);
        };

        const auto refused = qMakePair(int(QDialog::Rejected), QString("The server refused"));
        QCOMPARE(run(new DelegatedAsyncOperation("fails", "", fail), false), refused);
        QCOMPARE(run(new DelegatedAsyncOperation("fails", "", fail), true), refused);

        // There is nothing to say about the others, so they close by themselves
        QCOMPARE(run(new DelegatedAsyncOperation("succeeds", "", [](DelegatedAsyncOperation*) {}), false),
                 qMakePair(int(QDialog::Accepted), QString()));
        QCOMPARE(run(new DelegatedAsyncOperation("cancelled", "", [](DelegatedAsyncOperation*) { throw AsyncOperation::CancelledException(); }), false),
                 qMakePair(int(QDialog::Rejected), QString()));
    }

    void escDoesNotLeaveARunningOperation()
    {
        for (bool canCancel : {false, true})
        {
            std::atomic_bool finish{false};
            std::atomic_bool ended{false};
            auto* operation = new DelegatedAsyncOperation("runs", "", [&](DelegatedAsyncOperation* self)
            {
                while (!finish)
                    QThread::msleep(5);
                ended = true;
                if (self->IsCancelRequested())
                    throw AsyncOperation::CancelledException();
            });
            operation->SetCanCancel(true);
            ActionProgressDialog dialog(operation);
            dialog.setShowCancel(canCancel);

            bool stayedOpen = false;
            QTimer::singleShot(200, &dialog, [&]()
            {
                QTest::keyClick(&dialog, Qt::Key_Escape);
                dialog.close(); // As the window manager does
                stayedOpen = dialog.isVisible();
                finish = true;
            });
            const int result = dialog.exec();
            QVERIFY(stayedOpen);
            QVERIFY(ended);
            QCOMPARE(operation->IsCancelled(), canCancel);
            QCOMPARE(result, int(canCancel ? QDialog::Rejected : QDialog::Accepted));
            operation->deleteLater(); // Its thread may not be quite done with it
        }

        // Without an operation there is nothing to wait for
        ActionProgressDialog text("Please wait");
        text.show();
        QTest::keyClick(&text, Qt::Key_Escape);
        QVERIFY(!text.isVisible());
    }

    void editedVifKeepsWhatTheDialogDoesNotShow()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        const QVariantMap kept{{"locking_mode", "locked"},
                               {"ipv4_allowed", QVariantList{"10.0.0.5"}},
                               {"ipv6_allowed", QVariantList{"fe80::5"}},
                               {"other_config", QVariantMap{{"ethtool-gso", "off"}}}};
        QVariantMap record{{"uuid", "vif"}, {"VM", "OpaqueRef:vm"}, {"network", "OpaqueRef:net"}, {"device", "2"},
                           {"MAC", "aa:bb:cc:dd:ee:ff"}, {"qos_algorithm_type", ""}, {"qos_algorithm_params", QVariantMap()}};
        for (auto it = kept.constBegin(); it != kept.constEnd(); ++it)
            record.insert(it.key(), it.value());
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"uuid", "vm"}});
        cache->Update(XenObjectType::Network, "OpaqueRef:net", QVariantMap{{"uuid", "net"}, {"name_label", "net"}});
        cache->Update(XenObjectType::VIF, "OpaqueRef:vif", record);

        VIFDialog edit(cache->ResolveObject<VIF>("OpaqueRef:vif"));
        edit.show();
        edit.findChild<QSpinBox*>("spinBoxQoS")->setValue(2000);
        const QVariantMap edited = edit.getVifSettings();
        for (auto it = kept.constBegin(); it != kept.constEnd(); ++it)
            QCOMPARE(edited.value(it.key()), it.value());
        QCOMPARE(edited.value("device").toString(), QString("2"));
        QCOMPARE(edited.value("qos_algorithm_params").toMap().value("kbps").toString(), QString("2000"));

        VIFDialog add(cache->ResolveObject<VM>("OpaqueRef:vm"), 0);
        add.show();
        QCOMPARE(add.getVifSettings().value("other_config"), QVariant(QVariantMap()));
        QVERIFY(!add.getVifSettings().contains("locking_mode"));
    }

    void checkedNodesOfTheTreeAreShownAtOnce()
    {
        CustomTreeNode parent, child, other;
        CustomTreeView tree;
        tree.SetShowCheckboxes(true);
        tree.AddNode(&parent);
        tree.AddNode(&other);
        tree.AddChildNode(&parent, &child);
        QSignalSpy changed(&tree, &CustomTreeView::ItemCheckChanged);

        QTreeWidgetItem* parentItem = nullptr;
        for (int i = 0; i < tree.topLevelItemCount(); ++i)
        {
            if (tree.topLevelItem(i)->childCount() == 1)
                parentItem = tree.topLevelItem(i);
        }
        QVERIFY(parentItem);
        parentItem->child(0)->setCheckState(0, Qt::Checked); // Used to never return
        QCOMPARE(parentItem->checkState(0), Qt::Checked);
        QCOMPARE(parent.State(), Qt::Checked);
        QCOMPARE(other.State(), Qt::Unchecked);

        tree.setCurrentItem(parentItem);
        QTest::keyClick(&tree, Qt::Key_Space);
        QCOMPARE(parentItem->child(0)->checkState(0), Qt::Unchecked);
        QCOMPARE(changed.count(), 2);
    }

    void alertsAreSavedFromAnyPageOfTheDialog()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        // Neither whole percents nor whole minutes, so the page can't show it exactly
        const QString xml = "<config><variable><name value=\"cpu_usage\"/><alarm_trigger_level value=\"0.8555\"/>"
                            "<alarm_trigger_period value=\"90\"/><alarm_auto_inhibit_period value=\"3601\"/></variable></config>";
        const QVariantMap plain{{"uuid", "plain"}, {"other_config", QVariantMap()}};
        const QVariantMap alerted{{"uuid", "alerted"}, {"other_config", QVariantMap{{"perfmon", xml}}}};
        cache->Update(XenObjectType::VM, "OpaqueRef:plain", plain);
        cache->Update(XenObjectType::VM, "OpaqueRef:alerted", alerted);

        // As in VerticallyTabbedDialog, where another page is the current one when the user presses OK
        QStackedWidget pages;
        pages.addWidget(new QWidget());
        auto* page = new PerfmonAlertEditPage();
        pages.addWidget(page);
        pages.show();
        page->SetConnection(&connection);
        QVERIFY(!page->isVisible());

        page->SetXenObject(cache->ResolveObject(XenObjectType::VM, "OpaqueRef:alerted"), alerted, alerted);
        QVERIFY(!page->HasChanged());
        QCOMPARE(page->GetSubText(), QString("CPU"));
        page->SetXenObject(cache->ResolveObject(XenObjectType::VM, "OpaqueRef:plain"), plain, plain);
        QVERIFY(!page->HasChanged());
        QCOMPARE(page->GetSubText(), QString("None"));

        page->findChild<QGroupBox*>("groupBoxNetwork")->setChecked(true);
        page->findChild<QGroupBox*>("groupBoxMemory")->setChecked(true); // Only servers have this one
        QVERIFY(page->HasChanged());
        const std::unique_ptr<AsyncOperation> action(page->SaveSettings());
        QVERIFY(action != nullptr);
        QCOMPARE(page->GetSubText(), QString("Network"));
    }

    void emailNotificationsPageFollowsCheckbox()
    {
        PerfmonAlertOptionsPage page;
        QCheckBox* enable = page.findChild<QCheckBox*>("enableCheckBox");
        QLineEdit* email = page.findChild<QLineEdit*>("emailAddressLineEdit");
        QLineEdit* server = page.findChild<QLineEdit*>("smtpServerLineEdit");
        QLineEdit* port = page.findChild<QLineEdit*>("smtpPortLineEdit");
        QComboBox* language = page.findChild<QComboBox*>("languageComboBox");
        QVERIFY(enable && email && server && port && language);

        // C# defaults: off, port 25, the three mail languages with their codes
        QVERIFY(!enable->isChecked());
        QVERIFY(!email->isEnabled() && !server->isEnabled() && !port->isEnabled() && !language->isEnabled());
        QCOMPARE(port->text(), QString("25"));
        QCOMPARE(language->count(), 3);
        QCOMPARE(language->itemData(0).toString(), QString("en-US"));
        QCOMPARE(page.GetSubText(), QString("None defined"));
        QVERIFY(page.IsValidToSave());

        // Enabled, the fields must be valid before saving
        enable->setChecked(true);
        QVERIFY(email->isEnabled() && server->isEnabled() && port->isEnabled() && language->isEnabled());
        QVERIFY(!page.IsValidToSave());
        email->setText("admin@example.com");
        server->setText("smtp.example.com");
        QVERIFY(page.IsValidToSave());
        QCOMPARE(page.GetSubText(), QString("admin@example.com"));
        port->setText("70000");
        QVERIFY(!page.IsValidToSave());
    }
    void networkMtuChangeIsSavedAndReplugged()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Host, "OpaqueRef:host", QVariantMap{{"name_label", "host"}, {"PIFs", QVariantList{"OpaqueRef:pif"}}});
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"master", "OpaqueRef:host"}});
        cache->Update(XenObjectType::PIF, "OpaqueRef:pif",
                      QVariantMap{{"host", "OpaqueRef:host"}, {"network", "OpaqueRef:net"}, {"device", "eth1"},
                                  {"physical", true}, {"VLAN", -1}, {"currently_attached", true}, {"management", false}});
        cache->Update(XenObjectType::VM, "OpaqueRef:vm", QVariantMap{{"name_label", "vm"}, {"power_state", "Running"},
                                                                    {"guest_metrics", "OpaqueRef:metrics"}, {"metrics", "OpaqueRef:vm-metrics"}});
        cache->Update(XenObjectType::VMMetrics, "OpaqueRef:vm-metrics", QVariantMap{{"uuid", "vm-metrics"}});
        cache->Update(XenObjectType::VMGuestMetrics, "OpaqueRef:metrics",
                      QVariantMap{{"PV_drivers_version", QVariantMap{{"major", "8"}, {"minor", "2"}}}});
        cache->Update(XenObjectType::VM, "OpaqueRef:halted", QVariantMap{{"name_label", "off"}, {"power_state", "Halted"}});
        cache->Update(XenObjectType::VIF, "OpaqueRef:vif", QVariantMap{{"VM", "OpaqueRef:vm"}, {"currently_attached", true}});
        cache->Update(XenObjectType::VIF, "OpaqueRef:vif-off", QVariantMap{{"VM", "OpaqueRef:halted"}, {"currently_attached", false}});
        const QVariantMap networkData{{"name_label", "net"}, {"MTU", 1500}, {"other_config", QVariantMap()},
                                      {"PIFs", QVariantList{"OpaqueRef:pif"}},
                                      {"VIFs", QVariantList{"OpaqueRef:vif", "OpaqueRef:vif-off"}}};
        cache->Update(XenObjectType::Network, "OpaqueRef:net", networkData);

        NetworkGeneralEditPage page;
        page.SetConnection(&connection); // as VerticallyTabbedDialog does
        page.SetXenObject(cache->ResolveObject(XenObjectType::Network, "OpaqueRef:net"), networkData, networkData);
        QSpinBox* mtu = page.findChild<QSpinBox*>("mtuSpinBox");
        QVERIFY(mtu);
        QVERIFY(mtu->isEnabled());
        QVERIFY(!page.HasChanged());

        mtu->setValue(9000);
        QVERIFY(page.HasChanged());
        std::unique_ptr<AsyncOperation> action(page.SaveSettings());

        // The new MTU goes to the dialog's SaveChangesAction ...
        QCOMPARE(page.GetModifiedObjectData().value("MTU").toLongLong(), 9000LL);
        // ... and the network is replugged so that it takes effect: attached PIFs, VIFs of running VMs
        auto* replug = qobject_cast<UnplugPlugNetworkAction*>(action.get());
        QVERIFY(replug);
        QCOMPARE(replug->GetPIFRefs(), QStringList{"OpaqueRef:pif"});
        QCOMPARE(replug->GetVIFRefs(), QStringList{"OpaqueRef:vif"});

        // A running VM without I/O drivers can't take the change (C# runningVMsWithoutTools)
        cache->Update(XenObjectType::VMGuestMetrics, "OpaqueRef:metrics", QVariantMap());
        page.SetXenObject(cache->ResolveObject(XenObjectType::Network, "OpaqueRef:net"), networkData, networkData);
        QVERIFY(!mtu->isEnabled());
    }

    void unusualNetworkMtuStays()
    {
        XenConnection connection;
        XenCache* cache = connection.GetCache();
        cache->Update(XenObjectType::Host, "OpaqueRef:host", QVariantMap{{"name_label", "host"}});
        cache->Update(XenObjectType::Pool, "OpaqueRef:pool", QVariantMap{{"master", "OpaqueRef:host"}});
        NetworkGeneralEditPage page;
        page.SetConnection(&connection);
        QSpinBox* mtu = page.findChild<QSpinBox*>("mtuSpinBox");
        QVERIFY(mtu);
        for (const int value : {1400, 9500, 1500}) // The last one gets the usual range again
        {
            const QVariantMap data{{"name_label", "net"}, {"MTU", value}, {"other_config", QVariantMap()}};
            cache->Update(XenObjectType::Network, "OpaqueRef:net", data);
            page.SetXenObject(cache->ResolveObject(XenObjectType::Network, "OpaqueRef:net"), data, data);
            QCOMPARE(mtu->value(), value);
            QVERIFY(!page.HasChanged());
            QVERIFY(page.IsValidToSave());
        }
        QCOMPARE(mtu->minimum(), 1500);
        QCOMPARE(mtu->maximum(), 9216);
    }

    void permissionPageChecksTheRole()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");
        TransportTestServer server(QFINDTESTDATA("../xenlib/transport-testdata/server-cert.pem"),
                                   QFINDTESTDATA("../xenlib/transport-testdata/server-key.pem"), {TransportTestServer::Login});
        server.setPermissions({"vm-operator", "vm.start"});
        server.setKeepAlive();
        const int port = server.startListening();
        QVERIFY(port > 0);
        XenConnection connection;
        QVERIFY(connection.ConnectToHost("127.0.0.1", port, "test", "test"));
        QTRY_VERIFY_WITH_TIMEOUT(connection.IsTransportConnected(), 5000);
        XenAPI::Session session(&connection);
        QVERIFY(session.Login("test", "test"));
        session.SetOwnsSessionToken(false);
        connection.SetSession(&session);
        const auto noSession = qScopeGuard([&connection]() { connection.SetSession(nullptr); });
        QVERIFY(Role::ConnectionRequiresRbac(&connection));

        XenCache* cache = connection.GetCache();
        for (const QString& call : {"vm.start", "vm.set_affinity", "sr.create"})
            cache->Update(XenObjectType::Role, "OpaqueRef:" + call, QVariantMap{{"name_label", call}, {"subroles", QVariantList()}});
        cache->Update(XenObjectType::Role, "OpaqueRef:pool-admin",
                      QVariantMap{{"name_label", "pool-admin"}, {"subroles", QVariantList{"OpaqueRef:vm.start", "OpaqueRef:vm.set_affinity", "OpaqueRef:sr.create"}}});
        cache->Update(XenObjectType::Role, "OpaqueRef:vm-operator", QVariantMap{{"name_label", "vm-operator"}, {"subroles", QVariantList{"OpaqueRef:vm.start"}}});

        int limited = 0;
        const WizardRbacCheck allowed{"A %1 user cannot start", {"VM.start"}};
        const WizardRbacCheck warning{"A %1 user cannot place", {"VM.set_affinity"}, false, [&limited]() { ++limited; }};
        const WizardRbacCheck blocking{"A %1 user cannot create", {"VM.start", "SR.create"}};

        QWizard wizard;
        RbacWarningPage* page = new RbacWarningPage(&wizard);
        wizard.addPage(page);
        wizard.addPage(new QWizardPage(&wizard));
        const auto texts = [&](const QList<WizardRbacCheck>& checks)
        {
            page->SetPermissionChecks({&connection, &connection}, checks); // the same pool twice counts once
            wizard.restart();
            QStringList texts;
            for (const QLabel* label : page->findChildren<QLabel*>())
            {
                if (label->text().startsWith("A ") || label->text().startsWith("Check") || label->text().startsWith("Disconnected"))
                    texts.append(label->text().section(" ... ", -1));
            }
            return texts;
        };

        QCOMPARE(texts({allowed}), QStringList({"OK", "Check complete, you have full access to the features in this wizard."}));
        QVERIFY(page->isComplete());

        // Something is off limits: the wizard turns it off and goes on
        QCOMPARE(texts({allowed, warning}), QStringList({"Warning", "A VM Operator user cannot place"}));
        QVERIFY(page->isComplete());
        QCOMPARE(limited, 1);

        // Nothing to go on for: only that matters
        QCOMPARE(texts({allowed, warning, blocking}), QStringList({"Failed", "A VM Operator user cannot create"}));
        QVERIFY(!page->isComplete());
        QVERIFY(!wizard.button(QWizard::NextButton)->isEnabled());
        wizard.next();
        QVERIFY(wizard.currentPage() == page);
        QCOMPARE(limited, 1);

        // The user logs in as somebody else while the page is shown
        QCOMPARE(texts({allowed}).first(), QString("OK"));
        connection.SetSession(nullptr);
        QCOMPARE(texts({allowed}).size(), 1);
        QVERIFY(!page->isComplete());
        connection.SetSession(&session);
        cache->Update(XenObjectType::Role, "OpaqueRef:vm-operator",
                      QVariantMap{{"name_label", "vm-operator"}, {"subroles", QVariantList{"OpaqueRef:vm.start", "OpaqueRef:sr.create"}}});
        page->SetPermissionChecks({&connection}, {allowed, blocking});
        wizard.show();
        QVERIFY(page->isComplete());
        cache->Update(XenObjectType::Role, "OpaqueRef:vm-operator", QVariantMap{{"name_label", "vm-operator"}, {"subroles", QVariantList{"OpaqueRef:vm.start"}}});
        emit connection.CachePopulated();
        QVERIFY(!page->isComplete());

        // The title bar tells who is logged in to the server it is about
        QTRY_VERIFY(connection.IsConnected());
        TitleBar title;
        const QLabel* loggedIn = title.findChild<QLabel*>("loggedInLabel");
        QVERIFY(loggedIn && loggedIn->isHidden());
        title.SetTitle("vm", QIcon(), &connection);
        QCOMPARE(loggedIn->text(), QString("Logged in as: test (VM Operator)"));
        QVERIFY(!loggedIn->isHidden());
        connection.SetSession(nullptr);
        emit connection.ConnectionStateChanged();
        QVERIFY(loggedIn->isHidden());
        connection.SetSession(&session);
        emit connection.ConnectionStateChanged();
        QVERIFY(!loggedIn->isHidden());
        title.SetTitle("Alerts");
        QVERIFY(loggedIn->isHidden());
        title.SetTitle("vm", QIcon(), &connection);
        title.Clear();
        QVERIFY(loggedIn->isHidden());
    }

    void sshCommandOnlyTakesAddresses()
    {
        QCOMPARE(SshCommand::PickAddress({"fe80::1", "2001:db8::5", "10.0.0.5", "10.0.0.6"}), QString("10.0.0.5"));
        QCOMPARE(SshCommand::PickAddress({"", "0.0.0.0", "::", "2001:db8::5", "2001:db8::6"}), QString("2001:db8::5"));
        QCOMPARE(SshCommand::PickAddress({"x;touch /tmp/x", "10.0.0.5"}), QString("10.0.0.5"));
        for (const char* text : {"", "0.0.0.0", "x;touch /tmp/x", "10.0.0.5;touch /tmp/x", "$(touch /tmp/x)", "-oProxyCommand=x", "host.example"})
            QCOMPARE(SshCommand::PickAddress({text}), QString());
        QCOMPARE(SshCommand::PickAddress({"fe80::1%;touch /tmp/x"}), QString("fe80::1")); // any text is a valid scope

        // Never one argument that a terminal could give to a shell
        for (const char* terminal : {"x-terminal-emulator", "gnome-terminal", "konsole", "xfce4-terminal", "xterm"})
            QCOMPARE(SshCommand::TerminalArguments(terminal, "root@10.0.0.5").mid(1), QStringList({"ssh", "root@10.0.0.5"}));
        QVERIFY(SshCommand::TerminalArguments("other", "root@10.0.0.5").isEmpty());

        QCOMPARE(SshCommand::Url("root", "10.0.0.5"), QString("ssh://root@10.0.0.5"));
        QCOMPARE(SshCommand::Url("root", "2001:db8::5"), QString("ssh://root@[2001:db8::5]"));
        QCOMPARE(SshCommand::Url("user@corp", "10.0.0.5"), QString("ssh://user%40corp@10.0.0.5"));
    }

    void navigationMenusOpenWithoutSelectingTheirButton()
    {
        QWidget pane;
        QVBoxLayout layout(&pane);
        NavigationButtonBig plain;
        NavigationDropDownButtonBig big;
        NavigationDropDownButtonSmall small;
        layout.addWidget(&plain);
        layout.addWidget(&big);
        layout.addWidget(&small);
        QAction item("Tags", nullptr);
        big.setItemList({&item});
        small.setItemList({&item});
        plain.setChecked(true);
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));

        // An open menu blocks the click until it is closed
        QList<QMenu*> opened;
        QTimer closer;
        connect(&closer, &QTimer::timeout, &pane, [&opened]()
        {
            if (QMenu* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget()))
            {
                opened.append(menu);
                menu->close();
            }
        });
        closer.start(20);

        QTest::mouseClick(&big, Qt::LeftButton, Qt::NoModifier, QPoint(10, big.height() / 2)); // Not the arrow
        QCOMPARE(opened, QList<QMenu*>({big.dropDownMenu()}));
        QTest::mouseClick(&small, Qt::LeftButton);
        QCOMPARE(opened.size(), 2);
        QTest::keyClick(&big, Qt::Key_Space);
        QCOMPARE(opened.size(), 3);
        QVERIFY(!big.isChecked());
        QVERIFY(!small.isChecked());
        QVERIFY(plain.isChecked());

        // Choosing an item selects the button from the code
        big.setChecked(true);
        QVERIFY(big.isChecked());
        QVERIFY(!plain.isChecked());
    }

    void windowsCloseWithTheirConnection()
    {
        XenConnection connection, other;
        QPointer<QDialog> dialog(new QDialog);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        CloseWithConnection::Register(dialog, &connection);
        dialog->show();
        other.EndConnect();
        QVERIFY(dialog->isVisible());

        // The server goes while the window asks something: the code that asks goes on using the window
        bool stillThere = false;
        QTimer::singleShot(100, &connection, [&connection]() { connection.EndConnect(); });
        {
            QDialog question(dialog);
            question.exec();
            QTest::qWait(0);
            stillThere = !dialog.isNull();
        }
        QVERIFY(stillThere);
        QTRY_VERIFY_WITH_TIMEOUT(!dialog, 3000);
    }
};

QTEST_MAIN(XenAdminUiTests)
#include "test_main.moc"
