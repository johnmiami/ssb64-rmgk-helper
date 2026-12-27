/*
 * Rosalie's Mupen GUI - https://github.com/Rosalie241/RMG
 *  Copyright (C) 2020-2025 Rosalie Wanders <rosalie@mailbox.org>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License version 3.
 *  You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>.
 */
#include "Ssb64Bridge.hpp"
#include "OnScreenDisplay.hpp"

#include "MainWindow.hpp"
#include "UserInterface/Dialog/Lobby/LobbyClient.hpp"
#include "UserInterface/Dialog/Lobby/RollbackLobbyDialog.hpp"
#include "UserInterface/Widget/RomBrowser/RomBrowserWidget.hpp"

#include <RMG-Core/Callback.hpp>
#include <RMG-Core/Settings.hpp>
#include <RMG-Core/ExternalInput.hpp>

#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <QApplication>
#include <QCoreApplication>
#include <QMessageBox>
#include <QPointer>
#include <QJsonArray>
#include <QJsonDocument>

using namespace UserInterface;
using LobbyClient = UserInterface::Dialog::LobbyClient;

namespace
{
const char* stateName(LobbyClient::ConnectionState s)
{
    switch (s)
    {
    case LobbyClient::ConnectionState::Disconnected:   return "disconnected";
    case LobbyClient::ConnectionState::Connecting:     return "connecting";
    case LobbyClient::ConnectionState::Authenticating: return "authenticating";
    case LobbyClient::ConnectionState::Connected:      return "connected";
    case LobbyClient::ConnectionState::Failed:         return "failed";
    }
    return "unknown";
}

void bridgeLog(const QString& line)
{
    CoreAddCallbackMessage(CoreDebugMessageType::Info, ("SSB64 bridge: " + line).toStdString());
}

/* RMG-Input's mapping kinds (RMG-Input/common.hpp InputType). */
constexpr int kKey = -1, kPadButton = 0, kPadAxis = 1;

struct Bind
{
    int type, data, extra;
};

struct Control
{
    SettingsID type, name, data, extra;
    std::vector<Bind> binds;
};

#define SSB64_CONTROL(X) SettingsID::Input_##X##_InputType, SettingsID::Input_##X##_Name, SettingsID::Input_##X##_Data, SettingsID::Input_##X##_ExtraData

/* SSB64 Online's own default layout (libultraship ControllerDefaultMappings),
 * keys as SDL scancodes and the gamepad as SDL gamepad buttons and axes
 * (extra 1: the axis's positive side), on the helper's controller 1:
 * keyboard X/C = A/B, E/R = L/R, Z, Space = Start, arrows = C buttons,
 * T/G/F/H = D-pad, W/A/S/D = stick; gamepad A/B, LB = L, right trigger = R,
 * left trigger = Z, right stick = C buttons, left stick, D-pad. */
void applyDefaultControls()
{
    const std::string section = "Rosalie's Mupen GUI - Input Plugin Profile 0";
    const std::vector<Control> controls = {
        { SSB64_CONTROL(A),                { { kKey, 27, 0 }, { kPadButton, 0, 0 } } },
        { SSB64_CONTROL(B),                { { kKey, 6, 0 },  { kPadButton, 1, 0 } } },
        { SSB64_CONTROL(Start),            { { kKey, 44, 0 }, { kPadButton, 6, 0 } } },
        { SSB64_CONTROL(LeftShoulder),     { { kKey, 8, 0 },  { kPadButton, 9, 0 } } },
        { SSB64_CONTROL(RightShoulder),    { { kKey, 21, 0 }, { kPadAxis, 5, 1 } } },
        { SSB64_CONTROL(ZTrigger),         { { kKey, 29, 0 }, { kPadAxis, 4, 1 } } },
        { SSB64_CONTROL(CButtonUp),        { { kKey, 82, 0 }, { kPadAxis, 3, 0 } } },
        { SSB64_CONTROL(CButtonDown),      { { kKey, 81, 0 }, { kPadAxis, 3, 1 } } },
        { SSB64_CONTROL(CButtonLeft),      { { kKey, 80, 0 }, { kPadAxis, 2, 0 } } },
        { SSB64_CONTROL(CButtonRight),     { { kKey, 79, 0 }, { kPadAxis, 2, 1 } } },
        { SSB64_CONTROL(DpadUp),           { { kKey, 23, 0 }, { kPadButton, 11, 0 } } },
        { SSB64_CONTROL(DpadDown),         { { kKey, 10, 0 }, { kPadButton, 12, 0 } } },
        { SSB64_CONTROL(DpadLeft),         { { kKey, 9, 0 },  { kPadButton, 13, 0 } } },
        { SSB64_CONTROL(DpadRight),        { { kKey, 11, 0 }, { kPadButton, 14, 0 } } },
        { SSB64_CONTROL(AnalogStickUp),    { { kKey, 26, 0 }, { kPadAxis, 1, 0 } } },
        { SSB64_CONTROL(AnalogStickDown),  { { kKey, 22, 0 }, { kPadAxis, 1, 1 } } },
        { SSB64_CONTROL(AnalogStickLeft),  { { kKey, 4, 0 },  { kPadAxis, 0, 0 } } },
        { SSB64_CONTROL(AnalogStickRight), { { kKey, 7, 0 },  { kPadAxis, 0, 1 } } },
    };

    CoreSettingsSetValue(SettingsID::Input_PluggedIn, section, true);
    CoreSettingsSetValue(SettingsID::Input_DeviceType, section, 1);    /* InputDeviceType::Automatic */
    CoreSettingsSetValue(SettingsID::Input_DeviceName, section, std::string("Automatic"));
    for (const Control& c : controls)
    {
        std::vector<int> types, data, extra;
        std::vector<std::string> names;
        for (const Bind& b : c.binds)
        {
            types.push_back(b.type);
            data.push_back(b.data);
            extra.push_back(b.extra);
            names.push_back(std::string());
        }
        CoreSettingsSetValue(c.type, section, types);
        CoreSettingsSetValue(c.name, section, names);
        CoreSettingsSetValue(c.data, section, data);
        CoreSettingsSetValue(c.extra, section, extra);
    }
}
} // namespace

Ssb64Bridge::Ssb64Bridge(MainWindow* window, quint16 port) : QObject(window), m_window(window)
{
    connect(&m_socket, &QTcpSocket::readyRead, this, &Ssb64Bridge::onReadyRead);
    /* Whether the host's Start can be pressed (it waits for players and for
     * every path's ping), to the game when it changes. */
    m_startWatch.setInterval(250);
    connect(&m_startWatch, &QTimer::timeout, this, [this]() {
        if (m_window->rollbackLobbyDialog == nullptr)
            return;
        QString why;
        const bool ok = m_window->rollbackLobbyDialog->bridgeCanStart(&why);
        if (ok == m_canStart && why == m_startWhy)
            return;
        m_canStart = ok;
        m_startWhy = why;
        send({{"ev", "canstart"}, {"ok", ok}, {"why", why}});
    });
    m_startWatch.start();
    /* Each switch of RMG-K's main widget (ROM list, blank, picture): the
     * picture's crop again, and never the ROM list. */
    if (m_window->ui_Widgets != nullptr)
        connect(m_window->ui_Widgets, &QStackedWidget::currentChanged, this, [this](int) { cropPicture(); });
    connect(&m_socket, &QTcpSocket::connected, this, [this]() {
        // Every message at once, no Nagle batching.
        m_socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);
        bridgeLog("connected to the game");
        send({{"ev", "hello"}});
    });
    // The game is this program's only reason to run: without it, quit.
    connect(&m_socket, &QTcpSocket::disconnected, this, []() {
        bridgeLog("the game closed the connection; quitting");
        QCoreApplication::quit();
    });
    connect(&m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        bridgeLog("socket error: " + m_socket.errorString());
        if (m_socket.state() != QAbstractSocket::ConnectedState)
            QCoreApplication::quit();
    });

    // The ROM browser scans the folder the game filled; the lobby wants its
    // list (setRomLibrary) before it can tell which rooms this PC can join.
    m_romWait.setInterval(250);
    connect(&m_romWait, &QTimer::timeout, this, &Ssb64Bridge::tryStartLobby);
    m_romWait.start();

    // RMG-K's message boxes (room closed, kicked, ...) never show: their
    // words go to the game, which says them in its own screens.
    qApp->installEventFilter(this);

    m_socket.connectToHost(QStringLiteral("127.0.0.1"), port);
}

bool Ssb64Bridge::eventFilter(QObject* watched, QEvent* event)
{
    /* The picture's place, again after each layout of RMG-K's widgets. */
    if (watched == m_window->ui_Widgets && (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest))
        QTimer::singleShot(0, this, &Ssb64Bridge::cropPicture);

    if (event->type() == QEvent::Show)
    {
        if (QMessageBox* box = qobject_cast<QMessageBox*>(watched))
        {
            const QString text = box->text();
            bridgeLog("message box (closed, sent to the game): " + box->windowTitle() + ": " + text);
            send({{"ev", "notice"}, {"title", box->windowTitle()}, {"text", text}});
            QPointer<QMessageBox> guard(box);
            QTimer::singleShot(0, box, [guard]() {
                if (guard == nullptr)
                    return;
                // Its default answer, as pressing Enter would give.
                if (QAbstractButton* button = guard->defaultButton())
                    button->click();
                else
                    guard->accept();
            });
        }
    }
    return QObject::eventFilter(watched, event);
}

void Ssb64Bridge::onReadyRead()
{
    m_inbox += m_socket.readAll();
    int nl;
    while ((nl = m_inbox.indexOf('\n')) >= 0)
    {
        const QByteArray line = m_inbox.left(nl).trimmed();
        m_inbox.remove(0, nl + 1);
        if (line.isEmpty())
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(line);
        if (!doc.isObject())
        {
            bridgeLog("unreadable command: " + QString::fromUtf8(line.left(200)));
            continue;
        }
        handle(doc.object());
    }
}

void Ssb64Bridge::send(const QJsonObject& ev)
{
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return;
    m_socket.write(QJsonDocument(ev).toJson(QJsonDocument::Compact) + '\n');
}

bool Ssb64Bridge::ensureLobby()
{
    m_window->ensureRollbackLobbyDialog();
    Dialog::RollbackLobbyDialog* dialog = m_window->rollbackLobbyDialog;
    if (dialog == nullptr)
        return false;
    if (m_lobbyWired)
        return true;
    m_lobbyWired = true;

    LobbyClient* client = dialog->bridgeClient();
    connect(client, &LobbyClient::stateChanged, this, [this](LobbyClient::ConnectionState s) {
        send({{"ev", "state"}, {"state", stateName(s)}});
    });
    connect(client, &LobbyClient::helloFailed, this, [this](const QString& reason) {
        send({{"ev", "hellofail"}, {"reason", reason}});
    });
    connect(client, &LobbyClient::connectError, this, [this](const QString& message) {
        send({{"ev", "error"}, {"message", message}});
    });
    connect(client, &LobbyClient::roomListChanged, this, &Ssb64Bridge::sendRooms);
    connect(client, &LobbyClient::roomJoinOk, this, [this](quint64 roomId) {
        send({{"ev", "joinok"}, {"roomId", double(roomId)}});
    });
    connect(client, &LobbyClient::roomCreated, this, [this](quint64 roomId) {
        send({{"ev", "created"}, {"roomId", double(roomId)}});
    });
    connect(client, &LobbyClient::roomCreateFailed, this, [this](const QString& reason) {
        send({{"ev", "createfail"}, {"reason", reason}});
    });
    connect(client, &LobbyClient::roomJoinFailed, this, [this](const QString& reason) {
        send({{"ev", "joinfail"}, {"reason", reason}});
    });
    connect(client, &LobbyClient::roomStateChanged, this, [this](const QJsonObject& state) {
        send({{"ev", "room"}, {"data", state}});
    });
    connect(client, &LobbyClient::roomLeft, this, [this](QString reason) {
        /* Out of the room: no match goes on (one may have begun as the
         * player left). */
        if (CoreIsEmulationRunning())
        {
            bridgeLog("left the room with a match running: closing it");
            m_window->rollbackLobbyDialog->bridgeCloseMatch();
        }
        hideMatchWindow();
        if (m_leftByStart)
            reason = "start_held";
        m_leftByStart = false;
        send({{"ev", "left"}, {"reason", reason}});
    });
    connect(client, &LobbyClient::matchBegin, this, [this](quint64 matchId, const QList<LobbyClient::LobbyMatchPeer>&) {
        send({{"ev", "match"}, {"state", "begin"}, {"matchId", double(matchId)}});
    });
    return true;
}

void Ssb64Bridge::tryStartLobby()
{
    if (m_window->ui_Widget_RomBrowser == nullptr)
        return;
    const QMap<QString, CoreRomSettings> roms = m_window->ui_Widget_RomBrowser->GetModelData();
    if (roms.size() != m_romsSeen)
    {
        m_romsSeen = int(roms.size());
        QJsonArray list;
        for (auto it = roms.cbegin(); it != roms.cend(); ++it)
        {
            list.append(QJsonObject{
                {"path", it.key()},
                {"md5", QString::fromStdString(it.value().MD5).toUpper()},
                {"name", QString::fromStdString(it.value().GoodName)},
            });
        }
        send({{"ev", "roms"}, {"count", m_romsSeen}, {"roms", list}});
        if (ensureLobby())
            m_window->rollbackLobbyDialog->setRomLibrary(roms);
    }
    if (m_connectWanted && m_romsSeen > 0 && ensureLobby())
    {
        m_connectWanted = false;
        bridgeLog("connecting to the lobby as " + m_username);
        m_window->rollbackLobbyDialog->bridgeConnect(m_username);
    }
}

void Ssb64Bridge::sendRooms()
{
    if (m_window->rollbackLobbyDialog == nullptr)
        return;
    LobbyClient* client = m_window->rollbackLobbyDialog->bridgeClient();
    QJsonArray rooms;
    for (const auto& r : client->rooms())
    {
        rooms.append(QJsonObject{
            {"id", double(r.id)},
            {"name", r.name},
            {"hostId", double(r.hostId)},
            {"hostName", r.hostName},
            {"romName", r.romName},
            {"romMd5", r.romMd5},
            {"players", r.players},
            {"maxPlayers", r.maxPlayers},
            {"state", r.state},
            {"hasPassword", r.hasPassword},
            {"private", r.privateRoom},
            {"lateJoin", r.lateJoin},
        });
    }
    send({{"ev", "rooms"}, {"selfId", double(client->selfUserId())}, {"rooms", rooms}});
}

void Ssb64Bridge::handle(const QJsonObject& cmd)
{
    const QString name = cmd.value("cmd").toString();

    if (name == "pad")
    {
        // The game's read of its player-1 controller, as BUTTONS (see
        // ExternalInput.hpp), for this PC's controller 1.
        CoreSetExternalInput(0, static_cast<uint32_t>(cmd.value("v").toDouble()));
    }
    else if (name == "connect")
    {
        applyDefaultControls();
        // No frame counter over the game.
        CoreApplySsb64HelperVideoSettings();
        m_username = cmd.value("username").toString();
        m_connectWanted = true;
        tryStartLobby();
    }
    else if (name == "join")
    {
        if (ensureLobby())
            m_window->rollbackLobbyDialog->bridgeJoin(static_cast<quint64>(cmd.value("roomId").toDouble()));
    }
    else if (name == "create")
    {
        if (ensureLobby())
            m_window->rollbackLobbyDialog->bridgeCreate(cmd.value("name").toString(), cmd.value("romName").toString(),
                                                        cmd.value("md5").toString(), cmd.value("maxPlayers").toInt(2));
    }
    else if (name == "start")
    {
        if (ensureLobby() && !m_window->rollbackLobbyDialog->bridgeStart())
        {
            QString why;
            m_window->rollbackLobbyDialog->bridgeCanStart(&why);
            send({{"ev", "startfail"}, {"why", why}});
        }
    }
    else if (name == "leave")
    {
        if (ensureLobby())
            m_window->rollbackLobbyDialog->bridgeLeave();
    }
    else if (name == "window")
    {
        /* Windows: the game's own window (its HWND), followed exactly.
         * Elsewhere: its rectangle on the screen. */
        m_gameHandle = static_cast<quintptr>(cmd.value("hwnd").toDouble());
        m_gameRect = QRect(cmd.value("x").toInt(), cmd.value("y").toInt(), cmd.value("w").toInt(), cmd.value("h").toInt());
        if (m_window->isVisible())
            showMatchWindow();
    }
    else if (name == "quit")
    {
        QCoreApplication::quit();
    }
    else bridgeLog("unknown command: " + name);
}

void Ssb64Bridge::showMatchWindow()
{
    /* Not on top of everything: owned by the game window (below), it sits
     * just over the game and goes behind any window put over the game. */
    m_window->setWindowFlags(Qt::FramelessWindowHint | Qt::Tool);
    /* Black behind everything, and no ROM list (cropPicture). */
    m_window->setStyleSheet(QStringLiteral("QMainWindow, QStackedWidget { background: black; }"));
    m_window->ui_Widget_Dummy->setAutoFillBackground(true);
    {
        QPalette black = m_window->ui_Widget_Dummy->palette();
        black.setColor(QPalette::Window, Qt::black);
        m_window->ui_Widget_Dummy->setPalette(black);
    }
    cropPicture();
    /* Only the picture: no menu, toolbar or status bar around it. */
    m_window->ui_ShowMenubar = false;
    m_window->ui_ShowToolbar = false;
    m_window->ui_ShowStatusbar = false;
    m_window->menuBar()->hide();
    m_window->toolBar->hide();
    m_window->statusBar()->hide();
    if (m_gameRect.isValid())
        m_window->setGeometry(m_gameRect);
    m_window->show();
    m_window->raise();
    m_window->activateWindow();
    followGameWindow();
    cropPicture();
    if (!m_follow.isActive())
    {
        m_follow.setInterval(200);
        connect(&m_follow, &QTimer::timeout, this, &Ssb64Bridge::followGameWindow, Qt::UniqueConnection);
        m_follow.start();
    }
}

/* Over the game window's client area, in its physical pixels (whatever the
 * display scaling), so the match is where the game was; it follows the
 * game window if that moves. */
void Ssb64Bridge::followGameWindow()
{
    /* The match's screen, for the game (its C-Stick Smash and D-Pad Jump
     * work in matches only, as in its own). */
    const int scene = CoreGetSsb64Scene();
    if (scene != m_scene)
    {
        m_scene = scene;
        send({{"ev", "scene"}, {"v", scene}});
    }

    /* Start held 3 seconds (keyboard or controller): out of the match and
     * the room, back to the game. A short press still pauses. */
    if (!m_leftByStart && CoreGetStartHeldMs() >= 3000)
    {
        m_leftByStart = true;
        bridgeLog("Start held 3 s: leaving the match");
        if (ensureLobby())
            m_window->rollbackLobbyDialog->bridgeLeave();
    }

#ifdef _WIN32
    if (m_gameHandle == 0)
        return;
    HWND game = reinterpret_cast<HWND>(m_gameHandle);
    if (!IsWindow(game))
        return;
    RECT client;
    POINT origin = { 0, 0 };
    if (!GetClientRect(game, &client) || !ClientToScreen(game, &origin))
        return;
    const QRect want(origin.x, origin.y, client.right - client.left, client.bottom - client.top);
    // Where this window really is: RMG-K may have moved or sized it since.
    RECT own;
    const HWND self = reinterpret_cast<HWND>(m_window->winId());
    if (want == m_placed && GetWindowRect(self, &own) &&
        QRect(own.left, own.top, own.right - own.left, own.bottom - own.top) == want &&
        reinterpret_cast<HWND>(GetWindowLongPtrW(self, GWLP_HWNDPARENT)) == game)
        return;
    m_placed = want;
    /* Owned by the game window: always just above it, never above other
     * programs' windows; hidden with it when it's minimized. */
    if (reinterpret_cast<HWND>(GetWindowLongPtrW(self, GWLP_HWNDPARENT)) != game)
        SetWindowLongPtrW(self, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(game));
    SetWindowPos(self, HWND_TOP, want.x(), want.y(), want.width(), want.height(), SWP_NOACTIVATE | SWP_SHOWWINDOW);
#endif
}

/* Smash 64 draws a black border 10 of its 320x240 pixels wide on every
 * edge of its picture (the game's own matches leave it out). The picture
 * widget is made that much bigger than the window, centered, so the border
 * falls outside it and the match fills the window's height (the sides are
 * black either way). The game's emulation is untouched. */
void Ssb64Bridge::cropPicture()
{
    QStackedWidget* area = m_window->ui_Widgets;
    QWidget* picture = area->currentWidget();
    /* Never RMG-K's ROM list over the game: black (its blank widget) until
     * the match's picture is up. */
    if (picture == m_window->ui_Widget_RomBrowser)
    {
        area->setCurrentWidget(m_window->ui_Widget_Dummy);
        picture = m_window->ui_Widget_Dummy;
    }
    if (picture == nullptr)
        return;
    const QSize size = area->size();
    if (size.isEmpty())
        return;
    // Height-limited 4:3 picture: 240 rows shown in 220; else 320 in 300.
    const double scale = (size.width() * 3 >= size.height() * 4) ? 240.0 / 220.0 : 320.0 / 300.0;
    const int w = static_cast<int>(size.width() * scale + 0.5);
    const int h = static_cast<int>(size.height() * scale + 0.5);
    const QRect want((size.width() - w) / 2, (size.height() - h) / 2, w, h);
    if (picture->geometry() != want)
        picture->setGeometry(want);
    // RMG-K's messages and chat: inside the part that shows.
    OnScreenDisplaySetVisibleScale(static_cast<float>(scale));
}

void Ssb64Bridge::hideMatchWindow()
{
    m_follow.stop();
    m_placed = QRect();
    m_scene = -2;
    m_window->hide();
#ifdef _WIN32
    /* Back to the game: this program is in front, so it may hand that on. */
    if (m_gameHandle != 0 && IsWindow(reinterpret_cast<HWND>(m_gameHandle)))
        SetForegroundWindow(reinterpret_cast<HWND>(m_gameHandle));
#endif
}

void Ssb64Bridge::notifyEmulationStarted()
{
    /* A match the lobby began as the player was leaving (MATCH_BEGIN already
     * on its way): out of the room, it has nobody to play, so it's closed
     * and never shown over the game. */
    if (m_window->rollbackLobbyDialog != nullptr && !m_window->rollbackLobbyDialog->bridgeInRoom())
    {
        bridgeLog("a match started after leaving the room: closing it");
        m_window->rollbackLobbyDialog->bridgeCloseMatch();
        hideMatchWindow();
        send({{"ev", "match"}, {"state", "finished"}});
        return;
    }
    showMatchWindow();
    send({{"ev", "match"}, {"state", "started"}});
}

void Ssb64Bridge::notifyEmulationFinished()
{
    hideMatchWindow();
    send({{"ev", "match"}, {"state", "finished"}});
}
