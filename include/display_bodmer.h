#pragma once

//#define ENABLE_ST77XX_FRAMEBUFFER

#ifdef TFT_BODMER

#include "tusb.h"

#include "display_abstract.h"

#include "debug.h"
#include "serial_output.h"
#include "shared_debug.h"

#include "menu.h"

#ifdef BODMER_BUFFERED
    #include <Adafruit_GFX_Buffer.h>
    #include <Adafruit_GFX.h>
#endif
#define USE_SPI_DMA
#include <TFT_eSPI.h>

#ifdef USE_TINYUSB
    extern mutex_t __usb_mutex;
#endif

// wrapper so that we can get the framebuffer pointer out of the TFT_eSprite, which is needed for pushing out the framebuffer data over serial
class TFT_eSprite_Wrapper : public TFT_eSprite {
    public:
    TFT_eSprite_Wrapper(TFT_eSPI *tft) : TFT_eSprite(tft) {}
    
    int16_t *get_img() {
        return (int16_t*)TFT_eSprite::_img;
    }
};
//using TFT_eSprite = TFT_eSprite_Wrapper;

#include "colours.h"

#include "tft.h"

#ifndef TFT_CS
    #define TFT_CS        D7
#endif
#ifndef TFT_RST
    #define TFT_RST        -1 // Or set to -1 and connect to Arduino RESET pin
#endif
#ifndef TFT_DC
    #define TFT_DC         D0
#endif

#ifndef SCREEN_WIDTH
    #define SCREEN_WIDTH TFT_WIDTH
    //#define SCREEN_WIDTH TFT_HEIGHT
#endif
#ifndef SCREEN_HEIGHT
    #define SCREEN_HEIGHT TFT_HEIGHT
    //#define SCREEN_HEIGHT TFT_WIDTH
#endif
#ifndef SCREEN_ROTATION
    #define SCREEN_ROTATION 0
#endif

class DisplayTranslator_Bodmer : public DisplayTranslator {
    public:

    #ifdef BODMER_BUFFERED
        TFT_eSPI    actual = TFT_eSPI();
        Adafruit_GFX_Buffer<TFT_eSPI> *tft = new Adafruit_GFX_Buffer<TFT_eSPI>(240, 135, actual);
    #else
        #ifdef BODMER_SPRITE
            //TFT_eSPI    real_actual_espi = TFT_eSPI(); //SCREEN_HEIGHT, SCREEN_WIDTH);
            TFT_eSPI *real_actual_espi = nullptr;
            //TFT_eSprite real_actual_sprite = TFT_eSprite(&real_actual_espi);
            //TFT_eSprite actual = TFT_eSprite(&real_actual_espi);
            TFT_eSprite_Wrapper *actual = nullptr;
            uint16_t* sprPtr = nullptr;
            
            #if MENU_PERF_PARTIAL_UPDATES
            // Dirty Y-range for selective DMA push. Accumulated during a frame;
            // reset_dirty_region() clears it at frame start.
            int dirty_y_min = INT_MAX;
            int dirty_y_max = 0;
            #endif
            
            //TFT_eSprite *tft = &actual;
            TFT_eSprite *tft = nullptr;//&actual;
        #else
            TFT_eSPI    actual = TFT_eSPI();
            TFT_eSPI *tft = &actual;
        #endif        
    #endif

    /*virtual const char *get_message_format() { return "[%-39.39s]"; }
    virtual const char *get_header_format() { return "%-41s"; }
    virtual const char *get_header_open_format() { return ">>>%-38s"; }
    virtual const char *get_header_selected_format() { return "%-41s"; }*/

    DisplayTranslator_Bodmer() {

    }

    // for this translator (Adafruit GFX + GFX_Buffer), we seem to need to initialise dynamically instead of statically
    virtual void init() override {
        this->setup();
    }
    virtual void setup() {
        Debug_println(F("DisplayTranslator_Bodmer setup()..")); Serial_flush();

        real_actual_espi = new TFT_eSPI();
        actual = new TFT_eSprite_Wrapper(real_actual_espi);
        tft = actual;
        tft->init(); //SCREEN_WIDTH, SCREEN_HEIGHT);           // Init ST7789 240x135

        #if defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)
            // actual->setFreeFont(&TomThumb);
            actual->setFreeFont();
        #endif

        #ifdef BODMER_BUFFERED
            actual.initDMA();
            tft->setRotation(SCREEN_ROTATION);
            actual.setRotation(SCREEN_ROTATION);
            actual.startWrite();
        #else
            #ifdef BODMER_SPRITE
                real_actual_espi->setRotation(SCREEN_ROTATION);

                #if defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)
                    real_actual_espi->initDMA();
                #endif
                real_actual_espi->setSwapBytes(false);
                void *spriteMem = nullptr;
                if(SCREEN_ROTATION%2==1) {
                    spriteMem = actual->createSprite(SCREEN_HEIGHT, SCREEN_WIDTH);   // < - corrupts display in way that i did find mentioned in that thread !
                    real_actual_espi->fillRect(0, 0, SCREEN_HEIGHT, SCREEN_WIDTH, BLACK);
                } else {
                    spriteMem = actual->createSprite(SCREEN_WIDTH, SCREEN_HEIGHT);   // < - corrupts display in way that i did find mentioned in that thread !
                    real_actual_espi->fillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, BLACK);
                }
                sprPtr = (uint16_t*)spriteMem;
                tft->fillSprite(BLACK);
                tft->setRotation(SCREEN_ROTATION);
                real_actual_espi->startWrite();
            #else
                //actual.initDMA();
                //real_actual_espi.setRotation(2); //SCREEN_ROTATION);
                //actual.setRotation(SCREEN_ROTATION);
            #endif
        #endif
        //tft->setRotation(1);
        tft->fillScreen(BLACK);
        this->setTextWrap(true);
        tft->setCursor(0,0);
        tft->println(F("DisplayTranslator init()!"));

        Debug_println(F("did init()")); Serial_flush();
        Debug_println(F("did fillscreen()")); Serial_flush();
        delay(500);
        // large block of text
        //testdrawtext("Lorem ipsum dolor sit amet, consectetur adipiscing elit. Curabitur adipiscing ante sed nibh tincidunt feugiat. Maecenas enim massa, fringilla sed malesuada et, malesuada sit amet turpis. Sed porttitor neque ut ante pretium vitae malesuada nunc bibendum. Nullam aliquet ultrices massa eu hendrerit. Ut sed nisi lorem. In vestibulum purus a tortor imperdiet posuere. ", ST77XX_WHITE);
        //tft->useFrameBuffer(true);
    }


    // bodmer library doesn't expose the textwrap status, so remember it here instead
    bool enable_text_wrap = false;
    virtual void setTextWrap(bool enable_wrap) override {
        this->enable_text_wrap = enable_wrap;

        tft->setTextWrap(enable_wrap);
        real_actual_espi->setTextWrap(enable_wrap);
        actual->setTextWrap(enable_wrap);
    }
    virtual bool isTextWrap() override {
        return this->enable_text_wrap;
    }

    // this should work if this patch is ever accepted to the TFT_eSPI library: https://github.com/Bodmer/TFT_eSPI/pull/3380
    /*virtual bool setTextWrap(bool enable_wrap) override {
        tft->setTextWrap(enable_wrap);
        real_actual_espi->setTextWrap(enable_wrap);
        actual->setTextWrap(enable_wrap);
    }
    virtual bool isTextWrap() override {
        return tft->getTextWrap();
    }*/

    virtual void setCursor(int x, int y) override {
        tft->setCursor(x,y);
    }
    virtual void print(const char *text) override {
        tft->print(text);
    }
    virtual int getCursorX() override {
        return tft->getCursorX();
    }
    virtual int getCursorY() override {
        return tft->getCursorY();
    }
    virtual void setTextColor(uint16_t fg, uint16_t bg = BLACK) override {
        //Serial.printf("setTextColor setting fg=%0x,\tbg=%0x\n", fg, bg);
        tft->setTextColor(fg, bg);
    }
    virtual void setTextSize(int size) override {
        size = constrain(size, 0, 2);
        size += this->default_textsize;
        this->size = size;
        tft->setTextSize(this->size);
    }
    virtual void println(const char *txt) override {
        tft->println(txt);
    }
    virtual void drawRoundRect(int x, int y, int w, int h, int radius, int color) override {
        tft->drawRoundRect(x, y, w, h, radius, color);
    }
    virtual void fillRoundRect(int x, int y, int w, int h, int radius, int color) override {
        tft->fillRoundRect(x, y, w, h, radius, color);
    }
    virtual void println() {
        tft->println();
    }
    virtual void printc(char c) override {
        tft->print(c);
    }

    virtual int width() {
        // todo: sort this logic out properly
        #ifdef ILI9341_DRIVER
            if (SCREEN_ROTATION%2==0)
                return tft->width();
            else
                return tft->height();
        #else
            return tft->width();
        #endif
    }
    virtual int full_height() override {
        // todo: sort this logic out properly
        #ifdef ILI9341_DRIVER
            if (SCREEN_ROTATION%2==0)
                return tft->height();
            else
                return tft->width();
        #else
            return tft->height();
        #endif
    }
    virtual int getSingleRowHeight() override {
        return 6; // or is it 8?
    }
    /*virtual int getRowHeight() override {
        //return (tft->getTextSize()+1) * 6;
        //return tft->getTextBounds()
        if (this->size==0) return 8;
        return (this->size+1) * 6;   // TODO: figure out how to do this properly
    }*/
    virtual int characterWidth() override { 
        //return (tft->getTextSize()) * 6;
        return 6;
    };

    virtual void clear(bool force = false) override {
        #if !defined(BDOMER_BUFFERED) && !defined(BODMER_SPRITE)
            if (force)
        #endif
        #ifdef BODMER_SPRITE
            tft->fillRect(0, 0, width(), full_height(), BLACK);
        #else
            tft->fillScreen(BLACK);
        #endif
        tft->setTextColor(C_WHITE, BLACK);
        //tft->fillRect(0, 0, tft->width(), tft->height(), BLACK);
    }

    // Dirty rectangle tracking methods for selective Y-range DMA push
    #if MENU_PERF_PARTIAL_UPDATES
        virtual void set_dirty_region(int y_min, int y_max) override {
            #ifdef BODMER_SPRITE
                if (y_min < dirty_y_min) dirty_y_min = y_min;
                if (y_max > dirty_y_max) dirty_y_max = y_max;
            #endif
        }
        
        virtual void reset_dirty_region() override {
            #ifdef BODMER_SPRITE
                dirty_y_min = INT_MAX;
                dirty_y_max = 0;
            #endif
        }
        
        virtual bool has_dirty_region() const override {
            #ifdef BODMER_SPRITE
                return dirty_y_max > dirty_y_min;
            #else
                return false;
            #endif
        }
    #endif // MENU_PERF_PARTIAL_UPDATES

    virtual void start() override {
        DisplayTranslator::start();
        Debug_println("Display start.."); Serial_flush();
        //tft->updateScreenAsync(false);
    }

    virtual void updateDisplay() override {
        #ifdef BODMER_SPRITE
            //spr.fillSprite(random(0,pow(2,16)));
            if (this->ready()) {
                // Serial.println("updateDisplay sprite mode");
                int s_w, s_h;
                if (SCREEN_ROTATION%2==1) {
                    s_w = SCREEN_HEIGHT;
                    s_h = SCREEN_WIDTH;
                } else {
                    s_w = SCREEN_WIDTH;
                    s_h = SCREEN_HEIGHT;
                }

                #if defined(USE_DMA) || defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)
                    #if MENU_PERF_PARTIAL_UPDATES
                        // Selective Y-range DMA push — only transfer rows that were marked dirty.
                        if (has_dirty_region()) {
                            int push_y_min = constrain(dirty_y_min, 0, s_h - 1);
                            int push_y_max = constrain(dirty_y_max, push_y_min + 1, s_h);
                            int push_height = push_y_max - push_y_min;
                            if (push_height > 0) {
                                uint16_t *push_ptr = sprPtr + (push_y_min * s_w);
                                real_actual_espi->pushImageDMA(0, push_y_min, s_w, push_height, push_ptr);
                            }
                        } else {
                            real_actual_espi->pushImageDMA(0, 0, s_w, s_h, sprPtr);
                        }
                    #else
                        // Full-frame push (MENU_PERF_PARTIAL_UPDATES disabled).
                        real_actual_espi->pushImageDMA(0, 0, s_w, s_h, sprPtr);
                    #endif // MENU_PERF_PARTIAL_UPDATES
                #else
                    real_actual_espi->pushImage(0, 0, s_w, s_h, sprPtr);
                #endif
            }
        #endif
        //tft->updateScreenAsync(false);
        //tft->display();
        //tft->push
    }

    #ifdef BODMER_SPRITE
        virtual bool ready() override {
            #if defined(USE_DMA) || defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_RP2350)
                return !real_actual_espi->dmaBusy();
            #else
                return true;
            #endif
        }
    #endif

    virtual void drawLine(int x0, int y0, int x1, int y1, uint16_t color) override {
        tft->drawLine(x0, y0, x1, y1, color);
    }
    virtual void drawFastVLine(int x, int y, int height, uint16_t colour) override {
        actual->drawFastVLine(x, y, height, colour);
    }
    virtual void drawFastHLine(int x, int y, int width, uint16_t colour) override {
        actual->drawFastHLine(x, y, width, colour);
    }

    virtual void fillRect(int x, int y, int w, int h, uint16_t color) override {
        tft->fillRect(x, y, w, h, color);
    }
    virtual void fillCircle(int x, int y, int radius, uint16_t colour) override {
        actual->fillCircle(x, y, radius, colour);
    }
    virtual void drawRect(int x, int y, int w, int h, uint16_t color) override {
        actual->drawRect(x, y, w, h, color);
    }

    /*virtual void drawRGBBitmap(int x, int y, GFXcanvas16 *c) {
        //tft->drawBitmap(c, x, y)
        tft->drawRGBBitmap(x, y, c->getBuffer(), c->width(), c->height());
    }*/

    // RLE-encoded framebuffer send (count+value pairs) for faster transmission
    void sendRawFrame() {
        // Send (optionally RLE-encoded) 16-bit framebuffer to host. Protocol:
        // [==START-FRAME==][w:2][h:2][encoding:1][size:4][payload:size bytes][==END-FRAME==]
        // encoding: 0 = raw (uncompressed 16-bit little-endian words),
        //           1 = RLE (pairs of [count:uint16][value:uint16])
        // Payload for RLE: repeated [count:2][value:2] pairs.
        uint16_t w = width();
        uint16_t h = full_height();
        uint32_t total = (uint32_t)w * (uint32_t)h;

        // pointer to pixel data (16-bit words)
        uint16_t *pixels = (uint16_t*)actual->getPointer();
        if (!pixels) {
            Warn_println("viewer: framebuffer unavailable");
            return;
        }

        // First pass: compute encoded payload size for RLE without allocating
        uint32_t encoded_bytes = 0;
        uint32_t i = 0;
        while (i < total) {
            uint16_t val = pixels[i];
            uint32_t run = 1;
            while (i + run < total && pixels[i + run] == val && run < 0xFFFF) {
                run++;
            }
            encoded_bytes += 2 + 2; // count (2 bytes) + value (2 bytes)
            i += run;
        }

        uint8_t encoding = 1; // assume RLE
        uint32_t size = encoded_bytes;
        uint32_t raw_bytes = total * 2;
        // If RLE doesn't help, send raw instead
        if (encoded_bytes >= raw_bytes) {
            encoding = 0;
            size = raw_bytes;
        }

        foundling::SerialPacket frame;
        if (!frame) return;
        frame.print("==START-FRAME==");
        frame.write((const uint8_t*)&w, 2);
        frame.write((const uint8_t*)&h, 2);
        frame.write(&encoding, 1);
        frame.write((const uint8_t*)&size, 4);

        if (encoding == 0) {
            // send raw bytes (little-endian 16-bit words)
            frame.write((const uint8_t*)pixels, size);
        } else {
            // Second pass: stream encoded runs
            i = 0;
            while (i < total && frame) {
                uint16_t val = pixels[i];
                uint32_t run = 1;
                while (i + run < total && pixels[i + run] == val && run < 0xFFFF) {
                    run++;
                }
                uint16_t run16 = (uint16_t)run;
                frame.write((const uint8_t*)&run16, 2);
                frame.write((const uint8_t*)&val, 2);
                i += run;
            }
        }

        // end marker
        frame.print("==END-FRAME==");
        frame.finish();
    }

    virtual void push_framebuffer_serial() override {
        // get the framebuffer data from the actual_espi and push it out over serial
        if (foundling::serial_host_connected()) {
            // if (mutex_try_enter(&__usb_mutex, NULL)) {
                this->sendRawFrame();
            //     mutex_exit(&__usb_mutex);
            // }
        }
    }
    virtual const char* viewer_pixel_format() override { return "BGR565"; }
};

#endif