#include "PluginShots.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace txs::PluginShots
{
static constexpr int maxWidth = 480, maxHeight = 360;

juce::ChangeBroadcaster& changes()      { static juce::ChangeBroadcaster b; return b; }

juce::File folder (te::Engine& e)       { return e.getPropertyStorage().getAppPrefsFolder().getChildFile (juce::String::fromUTF8 ("Imágenes de plugins")); }

juce::File fileFor (te::Engine& e, const juce::String& id)
{
    return folder (e).getChildFile (juce::String::toHexString (id.hashCode64()) + ".png");
}

juce::String idOf (te::Plugin& p)
{
    if (auto ext = dynamic_cast<te::ExternalPlugin*> (&p))
        return ext->desc.createIdentifierString();

    return "basic:" + p.getPluginType();
}

bool has (te::Engine& e, const juce::String& id)            { return fileFor (e, id).existsAsFile(); }
juce::Image get (te::Engine& e, const juce::String& id)     { const auto f = fileFor (e, id); return f.existsAsFile() ? juce::ImageFileFormat::loadFrom (f) : juce::Image(); }

void forget (te::Engine& e, const juce::String& id)
{
    if (fileFor (e, id).deleteFile())
        changes().sendChangeMessage();
}

bool isBlank (const juce::Image& i)
{
    if (i.getWidth() < 8 || i.getHeight() < 8)
        return true;

    const auto first = i.getPixelAt (i.getWidth() / 2, i.getHeight() / 2);
    int different = 0;

    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < 40; ++x)
        {
            const auto c = i.getPixelAt (x * (i.getWidth() - 1) / 39, y * (i.getHeight() - 1) / 39);
            different += std::abs (c.getRed() - first.getRed()) + std::abs (c.getGreen() - first.getGreen()) + std::abs (c.getBlue() - first.getBlue()) > 24 ? 1 : 0;
        }

    return different < 16;      // uno de cada cien puntos
}

#if JUCE_WINDOWS
/** Lo de dentro de la ventana, tambien lo que pinta la tarjeta grafica y aunque la tape otra. */
static juce::Image grabWindow (HWND h)
{
    RECT r {};

    if (! GetClientRect (h, &r) || r.right < 8 || r.bottom < 8)
        return {};

    BITMAPINFO info {};
    info.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
    info.bmiHeader.biWidth = r.right;
    info.bmiHeader.biHeight = -r.bottom;        // de arriba abajo
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    juce::Image image;
    auto windowDc = GetDC (h);
    auto dc = CreateCompatibleDC (windowDc);

    if (auto bitmap = CreateDIBSection (dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0))
    {
        auto old = SelectObject (dc, bitmap);

        if (PrintWindow (h, dc, 1 | 2))         // PW_CLIENTONLY | PW_RENDERFULLCONTENT
        {
            GdiFlush();
            image = juce::Image (juce::Image::RGB, r.right, r.bottom, false, juce::SoftwareImageType());
            juce::Image::BitmapData to (image, juce::Image::BitmapData::writeOnly);

            for (int y = 0; y < r.bottom; ++y)
            {
                auto from = static_cast<const juce::uint8*> (bits) + (size_t) y * (size_t) r.right * 4;
                for (int x = 0; x < r.right; ++x, from += 4)
                    to.setPixelColour (x, y, juce::Colour (from[2], from[1], from[0]));
            }
        }

        SelectObject (dc, old);
        DeleteObject (bitmap);
    }

    DeleteDC (dc);
    ReleaseDC (h, windowDc);
    return image;
}
#endif

juce::Image grab (juce::Component& window, juce::Component& editor)
{
   #if JUCE_WINDOWS
    if (auto peer = window.getPeer(); peer != nullptr && window.getWidth() > 0)
        if (auto whole = grabWindow ((HWND) peer->getNativeHandle()); whole.isValid())
        {
            const auto area = window.getLocalArea (&editor, editor.getLocalBounds()).toFloat() * ((float) whole.getWidth() / (float) window.getWidth());
            if (auto part = whole.getClippedImage (area.toNearestInt().getIntersection (whole.getBounds())); ! isBlank (part))
                return part.createCopy();
        }
   #else
    juce::ignoreUnused (window);
   #endif

    return editor.createComponentSnapshot (editor.getLocalBounds());
}

bool save (te::Engine& e, const juce::String& id, const juce::Image& image)
{
    if (isBlank (image))
        return false;

    const auto scale = juce::jmin (1.0f, (float) maxWidth / (float) image.getWidth(), (float) maxHeight / (float) image.getHeight());
    const auto reduced = image.rescaled (juce::jmax (1, juce::roundToInt ((float) image.getWidth() * scale)), juce::jmax (1, juce::roundToInt ((float) image.getHeight() * scale)),
                                       juce::Graphics::highResamplingQuality);
    const auto file = fileFor (e, id);
    file.getParentDirectory().createDirectory();
    juce::TemporaryFile temp (file);

    {
        juce::FileOutputStream out (temp.getFile());
        if (! out.openedOk() || ! juce::PNGImageFormat().writeImageToStream (reduced, out))
            return false;
    }

    if (! temp.overwriteTargetFileWithTemporary())
        return false;

    changes().sendChangeMessage();
    return true;
}

static void attempt (juce::Component::SafePointer<juce::Component> window, juce::Component::SafePointer<juce::Component> editor, te::Engine& engine, juce::String id, int left)
{
    juce::Timer::callAfterDelay (left == 3 ? 1200 : 2500, [window, editor, &engine, id, left]
    {
        // La ventana es de la sesion y la sesion del motor: si sigue abierta, el motor tambien
        if (window == nullptr || editor == nullptr || has (engine, id))
            return;

        if (window->isShowing() && save (engine, id, grab (*window, *editor)))
            return;

        if (left > 1)
            attempt (window, editor, engine, id, left - 1);
    });
}

void windowOpened (juce::Component& window, juce::Component& editor, te::Plugin& p)
{
    if (const auto id = idOf (p); ! has (p.engine, id))
        attempt (&window, &editor, p.engine, id, 3);
}

} // namespace txs::PluginShots
