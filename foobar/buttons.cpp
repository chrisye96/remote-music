// Toolbar buttons for Columns UI: icons for the two playing track commands, shown pressed while
// the track is a favourite. Without Columns UI nobody asks for this service and it does nothing.

#include "favourites.h"

#include <algorithm>
#include <vector>

#include <columns_ui-sdk/ui_extension.h>

#include <objidl.h>
namespace Gdiplus { // its headers use the min and max macros, which NOMINMAX turns off
using std::max;
using std::min;
}
#include <gdiplus.h>

namespace {

// The shapes are Lucide 0.460.0 (ISC), on its grid of 24: "heart" and "disc-album"
void add_heart(Gdiplus::GraphicsPath& path)
{
    path.AddBezier(19.f, 14.f, 20.49f, 12.54f, 22.f, 10.79f, 22.f, 8.5f);
    path.AddArc(11.f, 3.f, 11.f, 11.f, 0.f, -90.f);
    path.AddBezier(16.5f, 3.f, 14.74f, 3.f, 13.5f, 3.5f, 12.f, 5.f);
    path.AddBezier(12.f, 5.f, 10.5f, 3.5f, 9.26f, 3.f, 7.5f, 3.f);
    path.AddArc(2.f, 3.f, 11.f, 11.f, -90.f, -90.f);
    path.AddBezier(2.f, 8.5f, 2.f, 10.8f, 3.5f, 12.55f, 5.f, 14.f);
    path.AddLine(5.f, 14.f, 12.f, 21.f);
    path.CloseFigure();
}

void add_disc_album(Gdiplus::GraphicsPath& path)
{
    path.AddArc(3.f, 3.f, 4.f, 4.f, 180.f, 90.f);
    path.AddArc(17.f, 3.f, 4.f, 4.f, 270.f, 90.f);
    path.AddArc(17.f, 17.f, 4.f, 4.f, 0.f, 90.f);
    path.AddArc(3.f, 17.f, 4.f, 4.f, 90.f, 90.f);
    path.CloseFigure();
    path.AddEllipse(7.f, 7.f, 10.f, 10.f);
    path.StartFigure();
    path.AddLine(12.f, 12.f, 12.01f, 12.f);
}

HBITMAP draw_icon(Kind kind, COLORREF colour, int width, int height)
{
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
    void* bits = nullptr;
    const HBITMAP result = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!result)
        return nullptr;

    ULONG_PTR token = 0;
    const Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok)
        return result;
    { // everything of GDI+ has to be gone before it shuts down
        Gdiplus::Bitmap bitmap(width, height, width * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
        Gdiplus::Graphics graphics(&bitmap);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        const float scale = std::min(width, height) / 24.f;
        graphics.TranslateTransform((width - 24.f * scale) / 2, (height - 24.f * scale) / 2);
        graphics.ScaleTransform(scale, scale);
        Gdiplus::Pen pen(Gdiplus::Color(GetRValue(colour), GetGValue(colour), GetBValue(colour)), 2.f);
        pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
        Gdiplus::GraphicsPath path;
        kind == Kind::song ? add_heart(path) : add_disc_album(path);
        graphics.DrawPath(&pen, &path);
    }
    Gdiplus::GdiplusShutdown(token);
    return result;
}

template <Kind kind>
class PlayingButton : public uie::button_v2, private PlayingStateListener {
public:
    const GUID& get_item_guid() const override { return playing_command_guids[static_cast<size_t>(kind)]; }

    HANDLE get_item_bitmap(unsigned, COLORREF colour, unsigned width, unsigned height, unsigned& handle_type) const override
    {
        handle_type = handle_type_bitmap;
        return draw_icon(kind, colour, static_cast<int>(width), static_cast<int>(height));
    }

    unsigned get_button_state() const override
    {
        const auto& state = playing_state();
        return uie::BUTTON_STATE_SHOW_TOOLTIP | (state.playing ? uie::BUTTON_STATE_ENABLED : 0)
            | (state.favourite[static_cast<size_t>(kind)] ? uie::BUTTON_STATE_PRESSED : 0);
    }

    void register_callback(uie::button_callback& callback) override
    {
        if (m_callbacks.empty())
            add_listener(this);
        m_callbacks.push_back(&callback);
    }

    void deregister_callback(uie::button_callback& callback) override
    {
        std::erase(m_callbacks, &callback);
        if (m_callbacks.empty())
            remove_listener(this);
    }

private:
    void on_playing_state_changed() override
    {
        const auto callbacks = m_callbacks;
        for (auto* callback : callbacks)
            callback->on_button_state_change(get_button_state());
    }
    std::vector<uie::button_callback*> m_callbacks;
};

uie::button_factory<PlayingButton<Kind::song>> g_song_button;
uie::button_factory<PlayingButton<Kind::album>> g_album_button;

} // namespace
