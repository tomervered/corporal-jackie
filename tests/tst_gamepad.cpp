// Gamepads as SDL hands them over: a pretend pad inside SDL is plugged in,
// pressed, held, pushed and pulled out, and InputRouter reads it the way it
// reads a real one. Built only where the app has SDL3.

#include "InputRouter.h"

#include <QGuiApplication>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>

#include <SDL3/SDL.h>

#include <memory>
#include <utility>

using namespace cj;

namespace {

// An Xbox pad with no plastic around it.
class Pad
{
public:
    Pad()
    {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.name = "Test pad";
        m_id = SDL_AttachVirtualJoystick(&desc);
        m_stick = m_id ? SDL_OpenJoystick(m_id) : nullptr;
    }
    ~Pad() { unplug(); }
    Q_DISABLE_COPY_MOVE(Pad)

    bool works() const { return m_stick; }
    void unplug()
    {
        if (!m_stick)
            return;
        SDL_CloseJoystick(std::exchange(m_stick, nullptr));
        SDL_DetachVirtualJoystick(m_id);
    }
    void button(SDL_GamepadButton button, bool down) { SDL_SetJoystickVirtualButton(m_stick, button, down); }
    void axis(SDL_GamepadAxis axis, double value) { SDL_SetJoystickVirtualAxis(m_stick, axis, Sint16(value * 32767)); }

private:
    SDL_JoystickID m_id = 0;
    SDL_Joystick* m_stick = nullptr;
};

} // namespace

class TestGamepad : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_window = std::make_unique<QQuickWindow>();
        m_window->show();
        m_window->requestActivate();
        QTRY_COMPARE(QGuiApplication::applicationState(), Qt::ApplicationActive);
        m_router = std::make_unique<InputRouter>();
        m_router->setContext(QStringLiteral("player"));
    }
    void cleanup()
    {
        m_router.reset();
        m_window.reset();
    }

    // Plugged in while the app runs, and pulled out again.
    void comesAndGoes()
    {
        m_router->attach(m_window.get());
        QVERIFY(!m_router->gamepadConnected());
        Pad pad;
        QVERIFY2(pad.works(), SDL_GetError());
        QTRY_VERIFY(m_router->gamepadConnected());
        pad.unplug();
        QTRY_VERIFY(!m_router->gamepadConnected());
        Pad again;
        QTRY_VERIFY(m_router->gamepadConnected());
    }

    // There before the app started: SDL sends no "added" for it.
    void wasThereFirst()
    {
        QVERIFY(SDL_InitSubSystem(SDL_INIT_GAMEPAD));
        {
            Pad pad;
            QVERIFY2(pad.works(), SDL_GetError());
            m_router->attach(m_window.get());
            QVERIFY(m_router->gamepadConnected());
            QSignalSpy actions(m_router.get(), &InputRouter::action);
            pad.button(SDL_GAMEPAD_BUTTON_SOUTH, true);
            QTRY_COMPARE(actions.size(), 1);
            QCOMPARE(actions.at(0).at(0).toString(), QStringLiteral("playPause"));
        }
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    }

    // Every button and stick does in the player what docs/CONTROLLERS.md says.
    void playerButtons_data()
    {
        QTest::addColumn<int>("button");
        QTest::addColumn<QString>("action");
        const auto row = [](const char* name, SDL_GamepadButton button, const char* action) {
            QTest::newRow(name) << int(button) << QString::fromLatin1(action);
        };
        row("A", SDL_GAMEPAD_BUTTON_SOUTH, "playPause");
        row("B", SDL_GAMEPAD_BUTTON_EAST, "back");
        row("X", SDL_GAMEPAD_BUTTON_WEST, "audioSubtitles");
        row("LB", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, "prevChapter");
        row("RB", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "nextChapter");
        row("left", SDL_GAMEPAD_BUTTON_DPAD_LEFT, "barLeft");
        row("right", SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "barRight");
        row("up", SDL_GAMEPAD_BUTTON_DPAD_UP, "barUp");
        row("down", SDL_GAMEPAD_BUTTON_DPAD_DOWN, "barDown");
        row("View", SDL_GAMEPAD_BUTTON_BACK, "volume");
        row("Menu", SDL_GAMEPAD_BUTTON_START, "playerSettings");
        row("right stick", SDL_GAMEPAD_BUTTON_RIGHT_STICK, "stats");
    }
    void playerButtons()
    {
        QFETCH(int, button);
        QFETCH(QString, action);
        m_router->attach(m_window.get());
        Pad pad;
        QTRY_VERIFY(m_router->gamepadConnected());
        QSignalSpy actions(m_router.get(), &InputRouter::action);
        pad.button(SDL_GamepadButton(button), true);
        QTRY_COMPARE(actions.size(), 1);
        QCOMPARE(actions.at(0).at(0).toString(), action);
        pad.button(SDL_GamepadButton(button), false);
        QTest::qWait(100);
        QCOMPARE(actions.size(), 1);
    }

    void playerSticks()
    {
        m_router->attach(m_window.get());
        Pad pad;
        QTRY_VERIFY(m_router->gamepadConnected());
        QSignalSpy actions(m_router.get(), &InputRouter::action);
        const auto push = [&](SDL_GamepadAxis axis, double value) {
            actions.clear();
            pad.axis(axis, value);
            QTest::qWait(60);
            pad.axis(axis, 0);
            QTest::qWait(60);
            return actions.isEmpty() ? QString() : actions.at(0).at(0).toString();
        };
        QCOMPARE(push(SDL_GAMEPAD_AXIS_LEFTX, -1), QStringLiteral("barLeft"));
        QCOMPARE(push(SDL_GAMEPAD_AXIS_LEFTY, 1), QStringLiteral("barDown"));
        QCOMPARE(push(SDL_GAMEPAD_AXIS_RIGHTX, 1), QStringLiteral("seekForward"));
        QCOMPARE(push(SDL_GAMEPAD_AXIS_RIGHTY, -1), QStringLiteral("volumeUp"));
        QCOMPARE(push(SDL_GAMEPAD_AXIS_LEFTX, 0.3), QString());   // a stick that drifts
    }

    // Pulled out with a direction held, nothing may go on moving.
    void pulledOutWhileHeld()
    {
        m_router->attach(m_window.get());
        Pad pad;
        QTRY_VERIFY(m_router->gamepadConnected());
        QSignalSpy actions(m_router.get(), &InputRouter::action);
        pad.button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true);
        QTRY_VERIFY(actions.size() >= 2);
        pad.unplug();
        QTRY_VERIFY(!m_router->gamepadConnected());
        actions.clear();
        QTest::qWait(400);
        QCOMPARE(actions.size(), 0);
    }

private:
    std::unique_ptr<QQuickWindow> m_window;
    std::unique_ptr<InputRouter> m_router;
};

QTEST_MAIN(TestGamepad)
#include "tst_gamepad.moc"
