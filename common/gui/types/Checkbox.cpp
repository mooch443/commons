#include "Checkbox.h"

namespace cmn::gui {
    IMPLEMENT(Checkbox::box_size) = Size2(15, 15);
    IMPLEMENT(Checkbox::margin)= float(5);

    void Checkbox::init() {
        set_scroll_enabled(true);
        set_scroll_limits(Rangef(0,0), Rangef(0,0));
        set_clickable(true);
        
        add_event_handler(HOVER, [this](auto) { this->set_dirty(); });
        add_event_handler(MBUTTON, [this](Event e) {
            if(e.mbutton.pressed || e.mbutton.button != 0 || not e.mbutton.started_here)
                return;
            
            _settings.checked = not _settings.checked;
            this->set_content_changed(true);
            
            _settings.callback();
        });
        
        _description.set(attr::Font_t{_settings.font});
        _box.set_fillclr(_settings.fill_clr);
        _box.set_lineclr(_settings.line_clr);
        _description.set(TextClr{_settings.text_clr});
        _description.set_txt(_settings.text);
        Entangled::set_bounds(_settings.bounds);
    }
    
    void Checkbox::update() {
        Entangled::set(FillClr{_settings.fill_clr.alpha(hovered() ? 150 : 100)});
        
        OpenContext([this](){
            advance_wrap(_box);
            if(_settings.checked) {
                const Float2_t pad = max(5.0, _box.height() * 0.25);
                add<Line>(Line::Point_t{_box.pos() + Vec2(pad)},
                          Line::Point_t{_box.pos() + _box.size() - Vec2(pad)},
                          LineClr{White},
                          Line::Thickness_t{2});
                add<Line>(Line::Point_t{_box.pos() + Vec2(pad, _box.height() - pad)},
                          Line::Point_t{_box.pos() + Vec2(_box.width() - pad, pad)},
                          LineClr{White},
                          Line::Thickness_t{2});
            }
            //advance(new Rect(Bounds(_box.pos() + Vec2(1, 1), _box.size() - Vec2(2, 2)), Black));
            if(!_settings.text.empty())
                advance_wrap(_description);
        });
        
        Float2_t box_height = max(15, _settings.bounds.height * 0.8 - margin * 2);
        _box.set(LineClr{hovered() || selected() ? Color{80,140,200,170} : _settings.line_clr});
        _box.set_bounds(Bounds{
            Vec2(margin, margin + (_settings.bounds.height - margin * 2 - box_height) * 0.5),
            Size2(box_height, box_height)
        });
        _description.set_pos(Vec2(box_height + _box.pos().x + margin, _settings.bounds.height * 0.5));
        _description.set(Origin{0, 0.5});
        
        if(!_settings.text.empty()) {
            Entangled::set_size(Size2{
                _description.width() + _description.pos().x + margin * 2,
                _settings.bounds.height
            });
        } else {
            Entangled::set_size(Size2(margin*3 + box_height, _settings.bounds.height));
        }
    }
}
