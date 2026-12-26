#include "platform/input.h"

#include <stdlib.h>

enum { MAX_PADS = 4, STICK_PRESSED = 16000, STICK_RELEASED = 8000 };

static struct {
    SDL_GameController *pads[MAX_PADS];
    Nav stick; /* direction the stick is held in, so it counts once */
} input;

static const struct {
    uint16_t scancode;
    uint8_t button;
} KEYS[] = {
    {SDL_SCANCODE_LEFT, BUTTON_LEFT},   {SDL_SCANCODE_A, BUTTON_LEFT},
    {SDL_SCANCODE_RIGHT, BUTTON_RIGHT}, {SDL_SCANCODE_D, BUTTON_RIGHT},
    {SDL_SCANCODE_UP, BUTTON_UP},       {SDL_SCANCODE_W, BUTTON_UP},
    {SDL_SCANCODE_DOWN, BUTTON_DOWN},   {SDL_SCANCODE_S, BUTTON_DOWN},
    {SDL_SCANCODE_SPACE, BUTTON_FIRE},  {SDL_SCANCODE_Z, BUTTON_FIRE},
    {SDL_SCANCODE_X, BUTTON_JUMP},      {SDL_SCANCODE_LSHIFT, BUTTON_JUMP},
    {SDL_SCANCODE_C, BUTTON_ZAP},       {SDL_SCANCODE_RETURN, BUTTON_ZAP},
};

static const struct {
    uint8_t pad_button, button;
} PAD_BUTTONS[] = {
    {SDL_CONTROLLER_BUTTON_DPAD_LEFT, BUTTON_LEFT},
    {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, BUTTON_RIGHT},
    {SDL_CONTROLLER_BUTTON_DPAD_UP, BUTTON_UP},
    {SDL_CONTROLLER_BUTTON_DPAD_DOWN, BUTTON_DOWN},
    {SDL_CONTROLLER_BUTTON_A, BUTTON_FIRE},
    {SDL_CONTROLLER_BUTTON_B, BUTTON_JUMP},
    {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, BUTTON_JUMP},
    {SDL_CONTROLLER_BUTTON_X, BUTTON_ZAP},
    {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, BUTTON_ZAP},
};

static unsigned pad_buttons(SDL_GameController *pad) {
    unsigned buttons = 0;
    for (size_t i = 0; i < SDL_arraysize(PAD_BUTTONS); i++)
        if (SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)PAD_BUTTONS[i].pad_button))
            buttons |= PAD_BUTTONS[i].button;
    int x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
    int y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
    if (x < -STICK_RELEASED) buttons |= BUTTON_LEFT;
    if (x > STICK_RELEASED) buttons |= BUTTON_RIGHT;
    if (y < -STICK_RELEASED) buttons |= BUTTON_UP;
    if (y > STICK_RELEASED) buttons |= BUTTON_DOWN;
    if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > STICK_RELEASED)
        buttons |= BUTTON_JUMP;
    if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > STICK_RELEASED)
        buttons |= BUTTON_ZAP;
    return buttons;
}

unsigned input_buttons(void) {
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    unsigned buttons = 0;
    for (size_t i = 0; i < SDL_arraysize(KEYS); i++)
        if (keys[KEYS[i].scancode]) buttons |= KEYS[i].button;
    for (int i = 0; i < MAX_PADS; i++)
        if (input.pads[i]) buttons |= pad_buttons(input.pads[i]);
    return buttons;
}

static void add_pad(int device) {
    for (int i = 0; i < MAX_PADS; i++)
        if (!input.pads[i]) {
            input.pads[i] = SDL_GameControllerOpen(device);
            return;
        }
}

static void remove_pad(SDL_JoystickID id) {
    for (int i = 0; i < MAX_PADS; i++) {
        SDL_GameController *pad = input.pads[i];
        if (!pad || SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)) != id) continue;
        SDL_GameControllerClose(pad);
        input.pads[i] = NULL;
    }
}

void input_shutdown(void) {
    for (int i = 0; i < MAX_PADS; i++)
        if (input.pads[i]) SDL_GameControllerClose(input.pads[i]);
    SDL_zero(input);
}

static Nav key_nav(SDL_Scancode key, bool typing) {
    switch (key) {
    case SDL_SCANCODE_UP: return NAV_UP;
    case SDL_SCANCODE_DOWN: return NAV_DOWN;
    case SDL_SCANCODE_LEFT: return NAV_LEFT;
    case SDL_SCANCODE_RIGHT: return NAV_RIGHT;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER: return NAV_ACCEPT;
    case SDL_SCANCODE_BACKSPACE:
    case SDL_SCANCODE_ESCAPE:
    case SDL_SCANCODE_AC_BACK: return NAV_BACK;
    case SDL_SCANCODE_PAUSE: return NAV_PAUSE;
    default: break;
    }
    if (typing) return NAV_NONE;
    switch (key) {
    case SDL_SCANCODE_W: return NAV_UP;
    case SDL_SCANCODE_S: return NAV_DOWN;
    case SDL_SCANCODE_A: return NAV_LEFT;
    case SDL_SCANCODE_D: return NAV_RIGHT;
    case SDL_SCANCODE_SPACE:
    case SDL_SCANCODE_Z: return NAV_ACCEPT;
    case SDL_SCANCODE_P: return NAV_PAUSE;
    default: return NAV_NONE;
    }
}

static Nav pad_nav(uint8_t button) {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return NAV_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return NAV_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return NAV_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return NAV_RIGHT;
    case SDL_CONTROLLER_BUTTON_A: return NAV_ACCEPT;
    case SDL_CONTROLLER_BUTTON_BACK: return NAV_BACK;
    case SDL_CONTROLLER_BUTTON_START: return NAV_PAUSE;
    default: return NAV_NONE;
    }
}

static Nav stick_nav(const SDL_ControllerAxisEvent *e) {
    bool across = e->axis == SDL_CONTROLLER_AXIS_LEFTX;
    if (!across && e->axis != SDL_CONTROLLER_AXIS_LEFTY) return NAV_NONE;
    Nav back = across ? NAV_LEFT : NAV_UP, forward = across ? NAV_RIGHT : NAV_DOWN;
    if (abs(e->value) < STICK_RELEASED) {
        if (input.stick == back || input.stick == forward) input.stick = NAV_NONE;
    } else if (abs(e->value) > STICK_PRESSED && !input.stick) {
        input.stick = e->value < 0 ? back : forward;
        return input.stick;
    }
    return NAV_NONE;
}

Nav input_nav(const SDL_Event *event, bool typing) {
    switch (event->type) {
    case SDL_KEYDOWN: {
        Nav nav = key_nav(event->key.keysym.scancode, typing);
        bool repeats = nav >= NAV_UP && nav <= NAV_RIGHT;
        return event->key.repeat && !repeats ? NAV_NONE : nav;
    }
    case SDL_CONTROLLERDEVICEADDED: add_pad(event->cdevice.which); break;
    case SDL_CONTROLLERDEVICEREMOVED: remove_pad(event->cdevice.which); break;
    case SDL_CONTROLLERBUTTONDOWN: return pad_nav(event->cbutton.button);
    case SDL_CONTROLLERAXISMOTION: return stick_nav(&event->caxis);
    }
    return NAV_NONE;
}
