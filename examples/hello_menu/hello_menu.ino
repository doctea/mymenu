// mymenu: two pages of controls on an ILI9341 display, driven by an encoder and two buttons.
//
// Hardware (Teensy 4.x): a 320x240 ILI9341 on SPI (SCLK 13, MOSI 11, MISO 12, CS 9, DC 10);
// an encoder on pins 2 and 3 with its push button on 4; a Back button on 5. These are Penfield's
// pins; change them in the build flags to suit your wiring.
//
// Build flags:
//   -DENABLE_SCREEN -DTFT_ILI9341_T3N
//   -DTFT_SCLK=13 -DTFT_MOSI=11 -DTFT_MISO=12 -DTFT_CS=9 -DTFT_DC=10 -DTFT_RST=-1
//   -DTFT_WIDTH=320 -DTFT_HEIGHT=240 -DSCREEN_ROTATION=1
//   -DENCODER_KNOB_L=2 -DENCODER_KNOB_R=3 -DENCODER_STEP_DIVISOR=4
//   -DPIN_BUTTON_A=4 -DPIN_BUTTON_B=5
// Libraries: foundling, mymenu, ILI9341_t3n, Encoder, Bounce2, Functional-Vlpp (doctea fork),
//            LinkedList.
//
// Turn the knob to move between items and pages, push to open an item, Back to go back.
// Add -DENABLE_REMOTE_VIEWER to mirror the screen to remote_viewer/viewer.py over USB serial.

#include <Arduino.h>
#include "display_ili9341_t3n.h"
#define DisplayTranslator_Configured DisplayTranslator_ILI9341_T3N
#include "menu.h"
#include "menu_io.h"
#include "menuitems.h"
#include "menuitems_numbers.h"
#include "menuitems_lambda.h"
#include "menuitems_action.h"

// mymenu reads these globals for its input.
Encoder knob(ENCODER_KNOB_L, ENCODER_KNOB_R);
Button pushButtonA;
Button pushButtonB;

DisplayTranslator_Configured display;
Menu *menu = nullptr;

uint8_t tempo = 120;
float swing = 0.0f;
bool  running = true;
void  reset_everything() { tempo = 120; swing = 0.0f; }
void  randomise_swing() { swing = random(0, 75) / 100.0f; }

void setup() {
    Serial.begin(115200);

    // Buttons wired between the pin and ground: pressed reads LOW.
    pushButtonA.attach(PIN_BUTTON_A, INPUT_PULLUP);
    pushButtonA.setPressedState(LOW);
    pushButtonB.attach(PIN_BUTTON_B, INPUT_PULLUP);
    pushButtonB.setPressedState(LOW);

    display.init();
    menu = new Menu(&display, true);

    // A new Menu starts on a page called "Main"; items added now go there.
    menu->add(new DirectNumberControl<uint8_t>("Tempo", &tempo, tempo, 40, 240));
    menu->add(new DirectNumberControl<float>("Swing", &swing, swing, 0.0f, 0.75f));
    menu->add(new LambdaToggleControl("Running",
        [](bool v) { running = v; },
        []() -> bool { return running; }));

    // add_page() creates a page, selects it, and sends later items there.
    menu->add_page("Tools");
    menu->add(new ActionItem("Randomise swing", randomise_swing));
    menu->add(new SeparatorMenuItem("Danger zone"));
    menu->add(new ActionConfirmItem("Reset", reset_everything));   // asks "Sure?" first

    menu->select_page(0);       // back to Main
    menu->start();
}

void loop() {
    menu->update_inputs();      // encoder and buttons
    menu->update_ticks(millis() / 20);
    menu->display();            // redraws what changed
}
