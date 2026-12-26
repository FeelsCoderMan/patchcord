#include "connection_screen.h"

#include "button.h"
#include "code_view.h"
#include "header.h"
#include "page.h"
#include "style.h"
#include "text.h"
#include "text_field.h"

#include <string.h>

// Everything is in the middle. These are the distances from the top of it.
#define DETAIL_TOP       38
#define LINE_STEP        25
#define CODE_TOP         90
#define CODE_BUTTON_TOP  (CODE_TOP + CODE_BOX_HEIGHT + 44)
#define BUTTON_TOP       114
// How high the middle part is, with and without a code.
#define CODE_HEIGHT      (CODE_BUTTON_TOP + BUTTON_HEIGHT)
#define MESSAGE_HEIGHT   (BUTTON_TOP + BUTTON_HEIGHT)
#define SPACE_FOR_HEADER 60

// What the page says in one state.
typedef struct {
    const char *headline;   // With %s for the name of the other device.
    const char *no_name;    // Instead of a name that is too long.
    const char *details[2]; // Up to two lines.
    const char *label;      // What the other device does.
} Words;

static Words words_for(ConnectorState state)
{
    static const char *const other = "the other device";
    switch (state) {
    case CONNECTOR_REACHING:
        return (Words){"Connecting to %s", other, {"Waiting for it to answer"}, "Waiting"};
    case CONNECTOR_SHOWING_CODE:
        return (Words){"Type this code on %s", other, {NULL}, "Waiting"};
    case CONNECTOR_ASKING:
        return (Words){"%s wants to connect", "This device", {NULL}, "Asking"};
    case CONNECTOR_CHECKING:
        return (Words){"Checking the code", other, {NULL}, "Asking"};
    case CONNECTOR_UNREACHABLE:
        return (Words){"Cannot reach %s",
                       other,
                       {"Try to connect from the other device instead.",
                        "A firewall or VPN on one of the computers may block it."},
                       "No answer"};
    case CONNECTOR_REJECTED:
        return (Words){"%s rejected the request", "The other device", {NULL}, "Rejected"};
    case CONNECTOR_EXPIRED:
        return (Words){
            "The code has expired", other, {"Connect again to get a new one"}, "Expired"};
    case CONNECTOR_NO_TRIES:
        return (Words){
            "Too many wrong codes", other, {"Connect again to get a new one"}, "Not connected"};
    case CONNECTOR_ENDED:
        return (Words){"The connection has ended", other, {NULL}, "Not connected"};
    case CONNECTOR_LOST:
        return (Words){
            "The connection was lost", other, {"The other device no longer answers"}, "No answer"};
    case CONNECTOR_IDLE:
    case CONNECTOR_CONNECTED: // These two have their own pages.
    case CONNECTOR_FAILED:
        break;
    }
    return (Words){
        "The request was cancelled", other, {"The other device closed it"}, "Not connected"};
}

// Tells whether there is nothing left to end.
static bool is_over(ConnectorState state)
{
    return state > CONNECTOR_CONNECTED;
}

static bool has_code(ConnectorState state)
{
    return state == CONNECTOR_SHOWING_CODE || state == CONNECTOR_ASKING;
}

static int center(void)
{
    Rectangle area = page_area();
    return (int)(area.x + area.width / 2);
}

static int middle_top(ConnectorState state)
{
    int height = has_code(state) ? CODE_HEIGHT : MESSAGE_HEIGHT;
    return (GetScreenHeight() - height + SPACE_FOR_HEADER) / 2;
}

// The button that ends the request or goes back. While our user types a code, it is on the right
// of the other one.
static Button end_button(ConnectorState state)
{
    int y = middle_top(state) + (has_code(state) ? CODE_BUTTON_TOP : BUTTON_TOP);
    if (state == CONNECTOR_ASKING) {
        return button_make(center() + GAP / 2, y, "Reject");
    }
    Button button = button_make(0, y, is_over(state) ? "Back to devices" : "Cancel");
    button.box.x = (float)center() - button.box.width / 2;
    return button_with_look(button, is_over(state) ? BUTTON_MAIN : BUTTON_PLAIN);
}

static Button try_button(void)
{
    Button button = button_make(0, middle_top(CONNECTOR_ASKING) + CODE_BUTTON_TOP, "Connect");
    int right = center() - GAP / 2;
    button.box.x = (float)right - button.box.width;
    return button_with_look(button, BUTTON_MAIN);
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
    Button button = end_button(status->state);
    bool over = is_over(status->state);
    // Enter only goes back, so that nobody disconnects by accident.
    if (button_clicked(&button) || IsKeyPressed(KEY_ESCAPE) || (over && IsKeyPressed(KEY_ENTER))) {
        return over ? CONNECTION_SCREEN_BACK : CONNECTION_SCREEN_END;
    }
    return CONNECTION_SCREEN_STAY;
}

static void draw_headline(const Words *words, const char *name, int y)
{
    const char *text = TextFormat(words->headline, name);
    if ((float)text_width(text, HEADING_SIZE) > page_area().width) {
        text = TextFormat(words->headline, words->no_name);
    }
    text_draw_centered(text, center(), y, HEADING_SIZE, COLOR_TEXT);
}

// Draws our code, or the boxes in which our user types the other one.
static void draw_code(const ConnectionScreen *screen, const ConnectorStatus *status, int64_t now_ms)
{
    int top = middle_top(status->state);
    int seconds = code_seconds_left(&status->code, now_ms);
    bool asking = status->state == CONNECTOR_ASKING;
    const char *text = "";
    if (asking) {
        text = status->wrong_code ? "That code is wrong. Try again. " : "Type the code it shows. ";
    }
    text_draw_centered(TextFormat("%s%d seconds left", text, seconds), center(), top + DETAIL_TOP,
                       TEXT_SIZE, status->wrong_code ? COLOR_ERROR : COLOR_QUIET);
    code_draw_boxes(asking ? screen->digits : status->code.digits, center(), top + CODE_TOP);
    if (asking) {
        Button try = try_button();
        button_draw(&try, is_complete(screen));
    }
}

void connection_screen_draw(const ConnectionScreen *screen, const ConnectorStatus *status,
                            const char *own_name, int64_t now_ms)
{
    Words words = words_for(status->state);
    NetHiddenIpText ip = net_ip_to_hidden_text(status->other.address.ip);
    // A device whose address was typed has no name yet.
    const char *name = status->other.name[0] == '\0' ? ip.text : status->other.name;
    HeaderSide self = {"This computer", own_name};
    HeaderSide other = {words.label, name};
    // The one that asks is on the left.
    bool other_asks = status->state == CONNECTOR_ASKING || status->state == CONNECTOR_CHECKING;
    header_draw_apart(other_asks ? &other : &self, other_asks ? &self : &other);

    int top = middle_top(status->state);
    draw_headline(&words, name, top);
    if (has_code(status->state)) {
        draw_code(screen, status, now_ms);
    }
    for (int i = 0; i < 2 && words.details[i] != NULL; i++) {
        text_draw_centered(words.details[i], center(), top + DETAIL_TOP + i * LINE_STEP, TEXT_SIZE,
                           COLOR_QUIET);
    }
    Button button = end_button(status->state);
    button_draw(&button, true);
}
