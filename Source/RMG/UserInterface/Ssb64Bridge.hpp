/*
 * Rosalie's Mupen GUI - https://github.com/Rosalie241/RMG
 *  Copyright (C) 2020-2025 Rosalie Wanders <rosalie@mailbox.org>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License version 3.
 *  You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>.
 */
#ifndef SSB64BRIDGE_HPP
#define SSB64BRIDGE_HPP

/*
 * SSB64 Online helper mode (--ssb64-helper <port>).
 *
 * SSB64 Online (a native PC port of Smash 64) shows RMG-K's rollback lobby
 * in its own screens and plays the matches through this program, which is
 * RMG-K itself with its windows hidden. The game listens on 127.0.0.1:<port>;
 * this connects to it and speaks one JSON object per line:
 *
 *   game -> helper   {"cmd":"connect","username":"..."}
 *                    {"cmd":"join","roomId":N}     {"cmd":"leave"}
 *                    {"cmd":"window","hwnd":H,"x":X,"y":Y,"w":W,"h":H}
 *                    {"cmd":"pad","v":BUTTONS}    {"cmd":"quit"}
 *   helper -> game   {"ev":"hello"} {"ev":"roms","count":N,"roms":[{path,md5,name}]}
 *                    {"ev":"state","state":"..."} {"ev":"hellofail","reason":"..."}
 *                    {"ev":"error","message":"..."}
 *                    {"ev":"rooms","selfId":N,"rooms":[...]}
 *                    {"ev":"joinok","roomId":N} {"ev":"joinfail","reason":"..."}
 *                    {"ev":"room","data":{...ROOM_STATE...}} {"ev":"left","reason":"..."}
 *                    {"ev":"match","state":"begin|started|finished"}
 *                    {"ev":"notice","title":"...","text":"..."}  (an RMG-K message box)
 *
 * The lobby connection, ICE, the pre-match sync and the match are RMG-K's own
 * code, unchanged: this only calls into them and reports what they do. While
 * a match plays, the game window's rectangle (the last "window") is where the
 * emulator's window goes, frameless, on top; it hides again afterwards.
 */

#include <QObject>
#include <QJsonObject>
#include <QRect>
#include <QString>
#include <QTcpSocket>
#include <QTimer>

namespace UserInterface
{
class MainWindow;

class Ssb64Bridge : public QObject
{
    Q_OBJECT

  public:
    Ssb64Bridge(MainWindow* window, quint16 port);

    void notifyEmulationStarted();
    void notifyEmulationFinished();

    bool eventFilter(QObject* watched, QEvent* event) override;

  private:
    void onReadyRead();
    void handle(const QJsonObject& cmd);
    void send(const QJsonObject& ev);
    void sendRooms();
    bool ensureLobby();
    void tryStartLobby();
    void showMatchWindow();
    void hideMatchWindow();
    void cropPicture();
    void followGameWindow();

    MainWindow* m_window;
    QTcpSocket m_socket;
    QByteArray m_inbox;
    QString m_username;
    bool m_lobbyWired = false;
    bool m_connectWanted = false;
    int m_romsSeen = -1;
    QTimer m_romWait;
    QRect m_gameRect;
    quintptr m_gameHandle = 0;   /* Windows: the game's HWND */
    QRect m_placed;
    QTimer m_follow;
    bool m_leftByStart = false;
    int m_scene = -2;
    QTimer m_startWatch;
    bool m_canStart = false;
    QString m_startWhy;
};
} // namespace UserInterface

#endif // SSB64BRIDGE_HPP
