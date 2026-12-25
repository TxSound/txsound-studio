#include "ConnectLink.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Connect
{
namespace
{
    const Api* testApi = nullptr;
    juce::String stationPath;           // el que tiene cargado Studio, fuera de la sesion

    bool isConnect (const te::ExternalPlugin& p)
    {
        return p.desc.pluginFormatName == "VST3" && p.desc.name.startsWith ("TxSound Connect");
    }

    /** El binario, si el plugin es una carpeta .vst3 (Contents/<arquitectura>/archivo). */
    juce::File binaryOf (const juce::File& bundle)
    {
        if (! bundle.isDirectory())
            return bundle;

        for (auto& folder : bundle.getChildFile ("Contents").findChildFiles (juce::File::findDirectories, false))
            for (auto& f : folder.findChildFiles (juce::File::findFiles, false))
                if (f.hasFileExtension ("vst3;so") || (folder.getFileName() == "MacOS" && f.getFileExtension().isEmpty()))
                    return f;

        return {};
    }

    struct Module { juce::String path; const Api* api = nullptr; };

    const Api* load (const juce::String& path)
    {
        // Las bibliotecas no se sueltan: el hilo de audio puede estar llamando a sus funciones mientras se quita el plugin.
        // Es la misma copia que tiene cargada el plugin; solo cuenta un uso mas
        static std::vector<Module> modules;

        for (auto& m : modules)
            if (m.path == path)
                return m.api;

        Module m { path, nullptr };
        auto* library = new juce::DynamicLibrary();

        if (library->open (binaryOf (juce::File (path)).getFullPathName()))
            if (auto get = (const Api* (*) (std::int32_t)) library->getFunction ("txConnectApi"))
                if (auto a = get (1); a != nullptr && a->version >= 1 && a->size >= (int) offsetof (Api, directionToTalent))
                    m.api = a;

        if (m.api == nullptr)
            delete library;

        modules.push_back (m);
        return m.api;
    }

    te::ExternalPlugin* find (te::Edit* edit)
    {
        if (edit != nullptr)
            for (auto p : te::getAllPlugins (*edit, false))
                if (auto x = dynamic_cast<te::ExternalPlugin*> (p); x != nullptr && isConnect (*x) && x->getAudioPluginInstance() != nullptr)
                    return x;

        return nullptr;
    }
}

bool hasDirectionLevel (const Api* a)
{
    return a != nullptr && a->size >= (int) (offsetof (Api, directionToTalent) + sizeof (a->directionToTalent)) && a->directionToTalent != nullptr;
}

const Api* api (te::Edit* edit)
{
    if (testApi != nullptr)
        return testApi;

    if (stationPath.isNotEmpty())
        return load (stationPath);

    auto p = find (edit);
    return p != nullptr ? load (p->desc.fileOrIdentifier) : nullptr;
}

State state (te::Edit* edit)
{
    if (auto a = api (edit))
        return a->listeners() < 0 ? State::noSender : State::ready;

    return stationPath.isNotEmpty() || find (edit) != nullptr ? State::old : State::absent;
}

int listeners (te::Edit* edit)
{
    auto a = api (edit);
    return a != nullptr ? juce::jmax (0, a->listeners()) : 0;
}

juce::String listenersText (int who)
{
    juce::StringArray s;
    if (who & voice)      s.add (T ("Locución"));
    if (who & direction)  s.add (T ("Dirección"));
    if (who & direction2) s.add (T ("Dirección 2"));

    if (s.size() < 2)
        return s[0];

    const auto last = s[s.size() - 1];
    s.remove (s.size() - 1);
    return s.joinIntoString (", ") + " y " + last;
}

void sendPicture (const Api& a, const juce::Image& image)
{
    static const auto name = juce::String (TXSTUDIO_PRODUCT_NAME) + T (" · vídeo");

    if (! image.isValid())
    {
        static const std::vector<std::uint8_t> black (640 * 360 * 4, 0);
        a.video (black.data(), 640, 360, 640 * 4, name.toRawUTF8());
        return;
    }

    const auto argb = image.convertedToFormat (juce::Image::ARGB);
    const juce::Image::BitmapData data (argb, juce::Image::BitmapData::readOnly);
    a.video (data.data, data.width, data.height, data.lineStride, name.toRawUTF8());
}

void stopPicture (const Api& a)             { a.video (nullptr, 0, 0, 0, nullptr); }

void setTestApi (const Api* a)              { testApi = a; }
void setStation (const juce::String& path)  { stationPath = path; }
} // namespace txs::Connect
