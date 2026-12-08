#ifndef _BUTTON_H
#define _BUTTON_H

#include <gui/types/Drawable.h>
#include <gui/types/Basic.h>
#include <gui/GuiTypes.h>
#include <gui/DrawStructure.h>
#include <gui/ControlsAttributes.h>
#include <gui/types/StaticText.h>

namespace cmn::gui {
    class Button : public Entangled {
    public:
        struct Settings {
            std::string text;
            Bounds bounds = Bounds(0, 0, 100, 33);
            Color fill_clr = Drawable::accent_color;
            std::optional<Color> line_clr;
            Color text_clr = White;
            bool toggleable = false;
            Font_t font = Font_t(0.75, Align::Center);
            Margins margins{0,0,0,0};
            Disabled_t disabled{false};
        };
        
    protected:
        Settings _settings;
        GETTER_I(bool, toggled, false);
        StaticText _text;
        
    public:
        template<typename... Args>
        Button(Args... args)
        {
            create(std::forward<Args>(args)...);
        }
        
        Button(Button&&) noexcept = default;
        Button& operator=(Button&&) noexcept = default;
        
        template<typename... Args>
        void create(Args... args) {
            if constexpr(not contains_type<Str, Args...>())
                set(Str{Settings{}.text});
            if constexpr(not contains_type<attr::Font_t, Args...>())
                set(Settings{}.font);
            if constexpr(not contains_type<FillClr, Args...>())
                set(FillClr{Settings{}.fill_clr});
            if constexpr(not contains_type<LineClr, Args...>()) {
                _settings.line_clr.reset();
            }
            if constexpr(not contains_type<TextClr, Args...>())
                set(TextClr{Settings{}.text_clr});
            if constexpr(not contains_type<Margins, Args...>())
                set(Settings{}.margins);
            if constexpr(not contains_type<Disabled_t, Args...>())
                set(Settings{}.disabled);

            (set(std::forward<Args>(args)), ...);
            init();
        }
        
    private:
        void init();
        
    public:
        using Entangled::set;
        void set(attr::Font_t font)   { _settings.font = font; }
        void set(attr::Loc loc) override    { _settings.bounds << loc; Entangled::set(loc); }
        void set(attr::FillClr clr) override;
        void set(attr::LineClr clr) override;
        void set(attr::TextClr clr) { _settings.text_clr = clr; _text.set(clr); }
        void set(attr::Margins margins) {
            if(_settings.margins == margins)
                return;
            _settings.margins = margins;
            set_dirty();
        }
        void set(Disabled_t disabled) {
            if(disabled == _settings.disabled)
                return;
            _settings.disabled = disabled;
            if(disabled)
                set_pointer_interaction(false);
            set_dirty();
        }
        void set(attr::Size size) override   {
            _settings.bounds << size;
            Entangled::set(size);
        }
        void set(attr::Box bounds) override   {
            _settings.bounds = bounds;
            Entangled::set(bounds);
        }
        void set(const Str& text) {
            set_txt(text);
        }
        void set(std::function<void()> on_click) {
            if(on_click)
                this->on_click([on_click](auto) { on_click(); });
        }
        
    public:
        //Button();
        //Button(Settings, std::function<void()> on_click = nullptr);
        virtual ~Button() {}
        
        using Ptr = derived_ptr<Button>;
        
        template<typename... Args>
        static Ptr MakePtr(Args... args)
        {
            return derived_ptr<Button>(new Button(std::forward<Args>(args)...));
        }
        
        const std::string& txt() const { return _settings.text; }
        void set_txt(const std::string& txt);
        void set_font(Font font);
        const Font& font() const;
        
        void set_text_clr(const Color & text_clr) {
            if ( _settings.text_clr == text_clr )
                return;
            
            _settings.text_clr = text_clr;
            _text.set(TextClr{text_clr});
            set_dirty();
        }
        
        void set_fill_clr(const Color& fill_clr);
        void set_line_clr(const std::optional<Color>& line_clr);
        
        void update() override;
        void mdown(Float2_t x, Float2_t y, bool left_button, bool system) override;
        void mup(Float2_t x, Float2_t y, bool left_button, bool started_here, bool system) override;
        void set_toggleable(bool v);
        void set_toggle(bool v);
        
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
        
        Size2 text_dims();
        
    private:
        LineClr calculate_line_clr() const;
    };
}

#endif
