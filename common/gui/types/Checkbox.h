#pragma once

#include <commons.pc.h>
#include <gui/types/Entangled.h>
#include <gui/DrawSFBase.h>
#include <gui/GuiTypes.h>
#include <gui/types/StaticText.h>

namespace cmn::gui {
class Checkbox : public Entangled {
public:
    struct Settings {
        std::string text;
        Bounds bounds = Bounds(0, 0, 100, 33);
        Color fill_clr = Color{50,50,50,200};
        Color line_clr = Color{100,100,100,50};
        Color text_clr = White;
        bool checked = false;
        Font_t font = Font_t(0.5);
        std::function<void()> callback = [](){};
    };
    
protected:
    Settings _settings;
    
    static const Size2 box_size;
    static const float margin;
    
    Rect _box;
    StaticText _description;
    
public:
    template<typename... Args>
    Checkbox(Args... args)
    {
        create(std::forward<Args>(args)...);
    }
    
    template<typename... Args>
    void create(Args... args) {
        if constexpr(not contains_type<Str, Args...>())
            set(Str{Settings{}.text});
        if constexpr(not contains_type<Font_t, Args...>())
            set(Settings{}.font);
        if constexpr(not contains_type<FillClr, Args...>())
            set(FillClr{Settings{}.fill_clr});
        if constexpr(not contains_type<LineClr, Args...>())
            set(LineClr{Settings{}.line_clr});
        if constexpr(not contains_type<TextClr, Args...>())
            set(TextClr{Settings{}.text_clr});
        if constexpr(not contains_type<Checked, Args...>())
            set(Checked{Settings{}.checked});

        (set(std::forward<Args>(args)), ...);
        init();
    }
    
private:
    void init();
    
public:
    using Entangled::set;
    void set(attr::Font_t font)   { set_font(font); }
    void set(attr::FillClr clr) override {
        if(clr != _settings.fill_clr) {
            _settings.fill_clr = clr;
            _box.set_fillclr(clr);
            set_content_changed(true);
        }
    }
    void set(attr::LineClr clr) override {
        if(clr != _settings.line_clr) {
            _settings.line_clr = clr;
            _box.set_lineclr(clr);
            set_content_changed(true);
        }
    }
    void set(attr::TextClr clr) {
        if(_settings.text_clr != clr) {
            _settings.text_clr = clr;
            _description.set(TextClr{clr});
            set_content_changed(true);
        }
    }
    void set(attr::Checked checked) { set_checked(checked); }
    void set(const Str& text) { set_text(text); }
    void set(std::function<void()> on_change) {
        if(on_change)
            this->on_change([on_change]() { on_change(); });
    }
    
    void on_change(const decltype(Settings::callback)& callback) {
        _settings.callback = callback;
    }
    
    void set_checked(bool checked) {
        if(checked == _settings.checked)
            return;
        
        _settings.checked = checked;
        set_content_changed(true);
    }
    
    bool checked() const { return _settings.checked; }
    
    void set_font(const Font& font) {
        if(_settings.font == font)
            return;
        
        _settings.font = font;
        _description.set(attr::Font_t{font});
        set_content_changed(true);
    }
    
    void set_text(const std::string& text) {
        if(_settings.text == text)
            return;
        
        _settings.text = text;
        _description.set_txt(_settings.text);
        
        set_content_changed(true);
    }
    
    void set_size(const Size2& size) override {
        if(not _settings.bounds.size().Equals(size)) {
            _settings.bounds << size;
            set_content_changed(true);
        }
        Entangled::set_size(attr::Size(size));
    }
    void set_bounds(const Bounds& bounds) override {
        if(not bounds.Equals(_settings.bounds)) {
            _settings.bounds = bounds;
            set_content_changed(true);
        }
        Entangled::set_bounds(bounds);
    }
    
protected:
    void update() override;
};
}
