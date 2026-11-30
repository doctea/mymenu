#pragma once
//#define ENABLE_ST77XX_FRAMEBUFFER

#ifdef TFT_ILI9341_T3N

#include "shared_debug.h"
#include <SPI.h>
#include <ILI9341_t3n.h>
// #include <fonts/FreeMono9pt7b.h>
// #include <ili9341_t3n_font_Arial.h>
//#include <Adafruit_GFX.h>
//#include <ILI9341_fonts.h>

#include "menu.h"
#include "display_abstract.h"
#include "colours.h"
#include "tft.h"

#include "debug.h"
#ifdef ENABLE_REMOTE_VIEWER
    #include "serial_output.h"
#endif

#ifndef SPI_SPEED
    #define SPI_SPEED 50000000
#endif

class DisplayTranslator_ILI9341_T3N : public DisplayTranslator {
    public:
	//ILI9341_t3n(uint8_t _CS, uint8_t _DC, uint8_t _RST = 255, uint8_t _MOSI=11, uint8_t _SCLK=13, uint8_t _MISO=12);
    ILI9341_t3n actual = ILI9341_t3n(TFT_CS, TFT_DC, TFT_RST, TFT_MOSI, TFT_SCLK, TFT_MISO);
    ILI9341_t3n *tft = &actual;
  
    virtual int get_row_character_width() override { return (this->width() / ((this->default_textsize+1) * this->characterWidth())); }  // 

    DisplayTranslator_ILI9341_T3N() {
        //this->tft = &actual; //ST7789_t3(TFT_CS, TFT_DC, TFT_RST);
        //this->tft = new ILI9341_t3n(TFT_CS, TFT_DC, TFT_RST, 11, 13, 12);
        this->setup();
    }

    uint16_t *allocate_framebuffer() {
        int CBALLOC = TFT_WIDTH*TFT_HEIGHT*sizeof(uint16_t);
        uint16_t *_we_allocated_buffer = (uint16_t *)extmem_malloc(CBALLOC+32);
        if (_we_allocated_buffer == NULL)
            return 0;	// failed 
        _we_allocated_buffer = (uint16_t*) (((uintptr_t)_we_allocated_buffer + 32) & ~ ((uintptr_t) (31)));
        memset(_we_allocated_buffer, 0, CBALLOC);	    
        return _we_allocated_buffer;
    }

    virtual void setup() {
        Debug_println(F("ili9341 setup()..")); Serial_flush();
        Serial_println(F("ili9341 setup()..")); Serial_flush();
        tft->begin(SPI_SPEED);
        tft->setRotation(SCREEN_ROTATION);
        #ifndef DONT_USE_EXTMEM_FRAMEBUFFER
            tft->setFrameBuffer(allocate_framebuffer());
        #endif
        tft->useFrameBuffer(true);

        tft->setFrameRateControl(30);   // 20 to flicker less than 30!
        tft->initDMASettings();
        tft->updateChangedAreasOnly(true);
        //tft->endUpdateAsync
        this->setTextWrap(true);

        tft->setFontAdafruit();
        // tft->setFont(Arial_10);
        // tft->setFont(&FreeMono9pt7b);

        tft->fillScreen(BLACK);
        //tft->setTextWrap(false);
        tft->println(F("DisplayTranslator_ILI9341 setup()!"));
        Debug_println(F("ili9341 did init()")); Serial_flush();
        //delay(500);
        // large block of text
        //testdrawtext("Lorem ipsum dolor sit amet, consectetur adipiscing elit. Curabitur adipiscing ante sed nibh tincidunt feugiat. Maecenas enim massa, fringilla sed malesuada et, malesuada sit amet turpis. Sed porttitor neque ut ante pretium vitae malesuada nunc bibendum. Nullam aliquet ultrices massa eu hendrerit. Ut sed nisi lorem. In vestibulum purus a tortor imperdiet posuere. ", ST77XX_WHITE);
        //tft->useFrameBuffer(true);
        Serial_println("finishing setup()");
    }

    virtual void setTextWrap(bool enable_wrap) {
        this->tft->setTextWrap(enable_wrap);
    }
    virtual bool isTextWrap() {
        return this->tft->getTextWrap();
    }
    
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
        return tft->width();
    }
    virtual int full_height() override {
        return tft->height();
    }

    virtual int getSingleRowHeight() override {
        return 8;
    }
    /*virtual int getRowHeight() override {
        return (tft->getTextSize()+1) * 8;
    }*/
    virtual int characterWidth() override { 
        //return (tft->getTextSize()) * 6;
        return 6;
    };

    virtual void clear(bool force = false) {
        //if (force) {
            tft->fillScreen(BLACK);
            //tft->fillRect(0,0,tft->width(),tft->height(),BLACK);
            tft->setTextColor(C_WHITE);
        //}
        //tft->fillRect(0, 0, tft->width(), tft->height(), BLACK);
    }

    virtual void start() override {
        DisplayTranslator::start();
        Debug_println("Display start.."); Serial_flush();
        //tft->updateScreenAsync(false);
        tft->useFrameBuffer(true);
        Debug_println("did useframebuffer()"); Serial_flush();
    }

    virtual void updateDisplay() {
        //Serial.println("updateDisplay..");
        //tft->updateScreenAsync(false);
        //tft->updateChangedAreasOnly(true);
        //if (/*ready() &&*/ !tft->asyncUpdateActive()) {
            tft->updateScreenAsync(false);
            //this->framebuffer_ready = false;
            //tft->updateScreen();
        //}
    }

    virtual bool ready() override {
        return !tft->asyncUpdateActive();
        //return this->framebuffer_ready;
    }

    virtual void drawLine(int x0, int y0, int x1, int y1, uint16_t color) override {
        tft->drawLine(x0, y0, x1, y1, color);
    }
    virtual void drawFastVLine(int x, int y, int height, uint16_t colour) override {
        tft->drawFastVLine(x, y, height, colour);   
    }
    virtual void drawFastHLine(int x, int y, int width, uint16_t colour) override {
        tft->drawFastHLine(x, y, width, colour);    
    }

    virtual void fillRect(int x, int y, int w, int h, uint16_t color) override {
        tft->fillRect(x, y, w, h, color);
    }
    virtual void fillCircle(int x, int y, int radius, uint16_t colour) override {
        tft->fillCircle(x, y, radius, colour);
    }
    virtual void drawRect(int x, int y, int w, int h, uint16_t color) override {
        tft->drawRect(x, y, w, h, color);
    }
    /*virtual void drawRGBBitmap(int x, int y, GFXcanvas16 *c) {
        //tft->drawBitmap(c, x, y)
        tft->drawRGBBitmap(x, y, c->getBuffer(), c->width(), c->height());
    }*/

    #ifdef ENABLE_REMOTE_VIEWER
    // Raw framebuffer send over serial.
    // Protocol: [==START-FRAME==][w:2][h:2][encoding:1][size:4][payload][==END-FRAME==]
    // encoding: 0 = raw 16-bit LE words.
    // Note: RLE was removed because ILI9341_t3n uses a live DMA-updated framebuffer;
    // a two-pass approach (size computation then payload) produces mismatches when the
    // buffer changes between passes.  Raw encoding has a fixed, pre-known size, so the
    // header is always consistent with the payload.  USB serial has enough throughput.
    void sendRawFrame() {
        uint16_t *pixels = tft->getFrameBuffer();
        if (!pixels) {
            Warn_println("viewer: framebuffer unavailable");
            return;
        }

        uint16_t w        = width();
        uint16_t h        = full_height();   // physical: whole framebuffer
        uint32_t raw_bytes = (uint32_t)w * (uint32_t)h * 2;
        uint8_t  encoding  = 0;

        foundling::SerialPacket frame;
        if (!frame) return;
        frame.print("==START-FRAME==");
        frame.write((const uint8_t*)&w,         2);
        frame.write((const uint8_t*)&h,         2);
        frame.write(&encoding,                  1);
        frame.write((const uint8_t*)&raw_bytes,  4);
        frame.write((const uint8_t*)pixels,     raw_bytes);
        frame.print("==END-FRAME==");
        frame.finish();
    }

    virtual void push_framebuffer_serial() override {
        if (foundling::serial_host_connected()) this->sendRawFrame();
    }
    #endif // ENABLE_REMOTE_VIEWER

    // -------------------------------------------------------------------------
    // Partial-update dirty region tracking (MENU_PERF_PARTIAL_UPDATES).
    //
    // ILI9341_t3n supports partial window writes via setAddrWindow() + pushPixels()
    // / DMA, so a real implementation could push only the dirty Y-range rows.
    // For now these are conservative stubs — they track the dirty range but the
    // updateDisplay() call still pushes the full framebuffer via the library's own
    // changed-areas tracking (updateChangedAreasOnly(true) is set in setup()).
    //
    // TODO: implement selective row push using:
    //   tft->setAddrWindow(0, dirty_y_min, width()-1, dirty_y_max-1);
    //   tft->pushPixels(framebuffer_ptr + dirty_y_min*width(), push_height*width());
    #if MENU_PERF_PARTIAL_UPDATES
    private:
        int _dirty_y_min = INT_MAX;
        int _dirty_y_max = 0;
    public:
        virtual void set_dirty_region(int y_min, int y_max) override {
            if (y_min < _dirty_y_min) _dirty_y_min = y_min;
            if (y_max > _dirty_y_max) _dirty_y_max = y_max;
        }
        virtual void reset_dirty_region() override {
            _dirty_y_min = INT_MAX;
            _dirty_y_max = 0;
        }
        virtual bool has_dirty_region() const override {
            return _dirty_y_max > _dirty_y_min;
        }
    #endif // MENU_PERF_PARTIAL_UPDATES
};

#endif
