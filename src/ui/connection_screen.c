#include "connection_screen.h"

#include "button.h"
#include "style.h"
#include "text.h"
#include "text_field.h"

#include <string.h>

#define HEADLINE_SIZE 30
#define CODE_SIZE     100
#define HEADLINE_TOP  140
#define DEVICE_TOP    (HEADLINE_TOP + HEADLINE_SIZE + GAP)
#define DETAIL_TOP    (DEVICE_TOP + TEXT_SIZE + MARGIN)
#define CODE_TOP      (DETAIL_TOP + TEXT_SIZE + GAP)

#define FIELD_WIDTH     240
#define FIELD_HEIGHT    70
#define FIELD_TEXT_SIZE 50

#define MS_PER_SECOND 1000

// What the screen says in one state.
typedef struct {
    const char *headline;
    const char *detail;
    const char *button;
} Words;

static Words words_for(ConnectorState state)
{
    switch (state) {
    case CONNECTOR_REACHING:
        return (Words){"Connecting", "Waiting for the other device to answer.", "Cancel"};
    case CONNECTOR_SHOWING_CODE:
        return (Words){"Type this code on the other device", "", "Cancel"};
    case CONNECTOR_ASKING:
        return (Words){"This device wants to connect", "", "Reject"};
    case CONNECTOR_CHECKING:
        return (Words){"Checking the code", "", "Cancel"};
    case CONNECTOR_CONNECTED:
        return (Words){"Connected", "Everything between the two devices is encrypted.",
                       "Disconnect"};
    case CONNECTOR_UNREACHABLE:
        return (Words){"Cannot reach this device",
                       "Its firewall must allow TCP port 47800, and Patchcord must be open.",
                       "Back"};
    case CONNECTOR_REJECTED:
        return (Words){"The other user rejected the request", "", "Back"};
    case CONNECTOR_EXPIRED:
        return (Words){"The code has expired", "Ask again to get a new one.", "Back"};
    case CONNECTOR_NO_TRIES:
        return (Words){"Too many wrong codes", "Ask again to get a new one.", "Back"};
    case CONNECTOR_ENDED:
        return (Words){"The connection has ended", "", "Back"};
    case CONNECTOR_LOST:
        return (Words){"The connection was lost", "The other device no longer answers.", "Back"};
    case CONNECTOR_IDLE:
    case CONNECTOR_FAILED:
        break;
    }
    return (Words){"The request was cancelled", "The other device closed it.", "Back"};
}

// Tells whether there is nothing left to end.
static bool is_over(ConnectorState state)
{
    return state > CONNECTOR_CONNECTED;
}

// The only button of this screen, at the bottom left.
static Button make_button(ConnectorState state)
{
    return button_make(MARGIN, GetScreenHeight() - MARGIN - BUTTON_HEIGHT, words_for(state).button);
}

// The field for the code, at the place where the other device shows it.
static Rectangle code_field(void)
{
    return (Rectangle){MARGIN, CODE_TOP, FIELD_WIDTH, FIELD_HEIGHT};
}

// Next to the field.
static Button try_button(void)
{
    int y = CODE_TOP + (FIELD_HEIGHT - BUTTON_HEIGHT) / 2;
    return button_make(MARGIN + FIELD_WIDTH + 2 * GAP, y, "Connect");
}

static bool is_complete(const ConnectionScreen *screen)
{
    return strlen(screen->digits) == CODE_LENGTH;
}

ConnectionScreenAction connection_screen_update(ConnectionScreen *screen,
                                                const ConnectorStatus *status)
{
    if (status->state == CONNECTOR_ASKING) {
        text_field_edit(screen->digits, sizeof screen->digits, "0123456789");
        Button try = try_button();
        bool enter = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
        if (is_complete(screen) && (enter || button_clicked(&try))) {
            return CONNECTION_SCREEN_TRY_CODE;
        }
    } else {
        *screen = (ConnectionScreen){0}; // What was typed belongs to one request only.
    }
    Button button = make_button(status->state);
    bool over = is_over(status->state);
    // Enter only goes back, so that nobody disconnects by accident.
    if (button_clicked(&button) || IsKeyPressed(KEY_ESCAPE) || (over && IsKeyPressed(KEY_ENTER))) {
        return over ? CONNECTION_SCREEN_BACK : CONNECTION_SCREEN_END;
    }
    return CONNECTION_SCREEN_STAY;
}

// Tells how long a code still works. Rounds up, so that it does not give 0 too early.
static int seconds_left(const Code *code, int64_t now_ms)
{
    int64_t left_ms = code->expires_ms > now_ms ? code->expires_ms - now_ms : 0;
    return (int)((left_ms + MS_PER_SECOND - 1) / MS_PER_SECOND);
}

// Draws the field for the code that the other device shows.
static void draw_prompt(const ConnectionScreen *screen, const ConnectorStatus *status,
                        int64_t now_ms)
{
    const char *text = status->wrong_code ? "That code is wrong. Try again." : "Type its code.";
    text_draw(TextFormat("%s Seconds left: %d", text, seconds_left(&status->code, now_ms)), MARGIN,
              DETAIL_TOP, TEXT_SIZE, status->wrong_code ? COLOR_ERROR : COLOR_QUIET);
    text_field_draw(code_field(), screen->digits, FIELD_TEXT_SIZE);
    Button try = try_button();
    button_draw(&try, is_complete(screen));
}

// Draws the code in two halves, "042 917", and how long it still works.
static void draw_code(const Code *code, int64_t now_ms)
{
    text_draw(TextFormat("Seconds left: %d", seconds_left(code, now_ms)), MARGIN, DETAIL_TOP,
              TEXT_SIZE, COLOR_QUIET);
    text_draw(TextFormat("%.3s %s", code->digits, code->digits + CODE_LENGTH / 2), MARGIN, CODE_TOP,
              CODE_SIZE, COLOR_ACCENT);
}

void connection_screen_draw(const ConnectionScreen *screen, const ConnectorStatus *status,
                            int64_t now_ms)
{
    Words words = words_for(status->state);
    text_draw(words.headline, MARGIN, HEADLINE_TOP, HEADLINE_SIZE, COLOR_TEXT);
    NetIpText ip = net_ip_to_text(status->other.address.ip);
    text_draw(TextFormat("%s  (%s)", status->other.name, ip.text), MARGIN, DEVICE_TOP, TEXT_SIZE,
              COLOR_TEXT);
    if (status->state == CONNECTOR_SHOWING_CODE) {
        draw_code(&status->code, now_ms);
    } else if (status->state == CONNECTOR_ASKING) {
        draw_prompt(screen, status, now_ms);
    } else {
        text_draw(words.detail, MARGIN, DETAIL_TOP, TEXT_SIZE, COLOR_QUIET);
    }
    Button button = make_button(status->state);
    button_draw(&button, true);
}
