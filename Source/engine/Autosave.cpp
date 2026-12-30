#include "Autosave.h"
#include "ui/Text.h"

using tx::T;

namespace txs
{

static const char* const minutesKey = "txAutosaveMinutes";
static const char* const dateFormat = "%Y-%m-%d %H.%M.%S";
static constexpr int dateLength = 19;

static juce::File markerFor (const juce::File& session)
{
    return Autosave::folderFor (session).getChildFile (session.getFileNameWithoutExtension() + ".pendiente");
}

/** «2026-12-22 12.30.05» al final del nombre (puede llevar detras « (2)»). */
static std::optional<juce::Time> dateIn (const juce::String& text)
{
    if (text.length() < dateLength)
        return {};

    const auto d = text.substring (0, dateLength);

    if (! d.replaceCharacters ("0123456789", "0000000000").equalsIgnoreCase ("0000-00-00 00.00.00"))
        return {};

    const auto n = [&d] (int from, int count) { return d.substring (from, from + count).getIntValue(); };
    return juce::Time (n (0, 4), n (5, 2) - 1, n (8, 2), n (11, 2), n (14, 2), n (17, 2));
}

static juce::File newCopyFile (const juce::File& session, juce::Time time)
{
    return Autosave::folderFor (session).getNonexistentChildFile (session.getFileNameWithoutExtension() + " " + time.formatted (dateFormat),
                                                                 session.getFileExtension());
}

//==============================================================================
Autosave::Autosave (te::Edit& e) : edit (e)
{
    lastChangeCopied = edit.getTimeOfLastChange();
    lastTime = juce::Time::getMillisecondCounterHiRes();
    startTimer (5000);
}

double Autosave::minutes (te::Engine& e)
{
    return juce::jlimit (0.0, 60.0, e.getPropertyStorage().getPropertiesFile().getDoubleValue (minutesKey, defaultMinutes));
}

void Autosave::setMinutes (te::Engine& e, double m)
{
    e.getPropertyStorage().getPropertiesFile().setValue (minutesKey, juce::jlimit (0.0, 60.0, m));
}

void Autosave::timerCallback()
{
    const double every = minutes (edit.engine) * 60000.0;

    if (every > 0.0 && juce::Time::getMillisecondCounterHiRes() - lastTime >= every)
        copyNow();
}

void Autosave::saved()
{
    lastChangeCopied = edit.getTimeOfLastChange();
    lastTime = juce::Time::getMillisecondCounterHiRes();
    pluginsPending = false;
    discardPending (edit.editFileRetriever());
}

bool Autosave::copyNow()
{
    const auto change = edit.getTimeOfLastChange();

    if (edit.isRendering() || ! edit.hasChangedSinceSaved() || (change == lastChangeCopied && ! pluginsPending))
        return false;

    const auto session = edit.editFileRetriever();
    auto& tr = edit.getTransport();
    const bool quiet = ! tr.isPlaying() && ! tr.isRecording();

    if (session == juce::File() || (change == lastChangeCopied && ! quiet))
        return false;           // solo falta preguntar a los plugins: se espera a que pare

    if (quiet)
        edit.flushState();

    lastTime = juce::Time::getMillisecondCounterHiRes();
    lastChangeCopied = change;
    pluginsPending = ! quiet;

    // La posicion del cursor y la hora del ultimo cambio van en la sesion, pero no son motivo para otra copia
    auto state = edit.state.createCopy();
    state.removeChild (state.getChildWithName (te::IDs::TRANSPORT), nullptr);
    state.removeProperty (te::IDs::lastSignificantChange, nullptr);
    juce::MemoryOutputStream bytes;
    state.writeToStream (bytes);
    juce::uint64 content = 14695981039346656037ull;         // FNV-1a

    for (size_t i = 0; i < bytes.getDataSize(); ++i)
        content = (content ^ static_cast<const juce::uint8*> (bytes.getData())[i]) * 1099511628211ull;

    if (content == lastContent && markerFor (session).existsAsFile())
        return false;

    const auto now = juce::Time::getCurrentTime();
    const auto folder = folderFor (session);
    const bool folderOk = folder.createDirectory().wasOk();
    const auto file = newCopyFile (session, now);
    const auto xml = edit.state.createXml();

    // La copia primero y la marca despues: si se corta a medias, la marca sigue senalando a la anterior, que esta entera
    if (! folderOk || xml == nullptr || ! xml->writeTo (file) || ! markerFor (session).replaceWithText (file.getFileName()))
    {
        if (! std::exchange (errorShown, true) && onError)
            onError (folder.getFullPathName());

        return false;
    }

    lastContent = content;

    const auto all = copies (session);

    for (size_t i = (size_t) maxCopies; i < all.size(); ++i)
        if (all[i].file != file)
            all[i].file.deleteFile();

    return true;
}

//==============================================================================
juce::File Autosave::folderFor (const juce::File& session)
{
    return session.getSiblingFile ("Copias de seguridad");
}

std::vector<Autosave::Copy> Autosave::copies (const juce::File& session)
{
    std::vector<Copy> r;
    const auto prefix = session.getFileNameWithoutExtension() + " ";

    for (auto& f : folderFor (session).findChildFiles (juce::File::findFiles, false, "*" + session.getFileExtension()))
        if (const auto name = f.getFileNameWithoutExtension(); name.startsWithIgnoreCase (prefix))
            if (const auto date = dateIn (name.substring (prefix.length())))        // asi «Spot» no se queda con las de «Spot 2»
                r.push_back ({ f, *date });

    std::sort (r.begin(), r.end(), [] (auto& a, auto& b)
    {
        return a.time != b.time ? a.time > b.time : a.file.getFileName().compareNatural (b.file.getFileName()) > 0;
    });
    return r;
}

bool Autosave::isReadable (const juce::File& f)
{
    // Cortado dentro de la primera etiqueta, tras un espacio o un «=», JUCE no da error: hay que ver tambien que este cerrado
    const auto text = f.existsAsFile() ? f.loadFileAsString().trimEnd() : juce::String();
    if (! text.endsWith ("</" + te::IDs::EDIT.toString() + ">") && ! text.endsWith ("/>")) return false;

    return juce::XmlDocument (text).getDocumentElementIfTagMatches (te::IDs::EDIT.toString()) != nullptr;
}

std::optional<Autosave::Copy> Autosave::pending (const juce::File& session)
{
    const auto all = copies (session);

    if (all.empty())
        return {};

    if (const auto marker = markerFor (session); marker.existsAsFile())
    {
        const auto name = marker.loadFileAsString().trim();

        for (auto& c : all)
            if (c.file.getFileName() == name && isReadable (c.file))
                return c;
    }
    else if (isReadable (session))
    {
        return {};
    }

    // La marca o la sesion estan estropeadas: la mas reciente que se pueda leer
    for (auto& c : all)
        if (isReadable (c.file))
            return c;

    return {};
}

void Autosave::discardPending (const juce::File& session)
{
    markerFor (session).deleteFile();
}

juce::Result Autosave::recover (const juce::File& session)
{
    const auto copy = pending (session);

    if (! copy)
        return juce::Result::fail (T ("No hay ninguna copia que recuperar."));

    if (session.existsAsFile() && ! session.copyFileTo (newCopyFile (session, session.getLastModificationTime())))
        return juce::Result::fail (T ("No se ha podido apartar la sesión guardada, así que no se ha cambiado nada. Comprueba que hay sitio en el disco."));

    juce::TemporaryFile temp (session);

    if (! copy->file.copyFileTo (temp.getFile()) || ! temp.overwriteTargetFileWithTemporary())
        return juce::Result::fail (T ("No se ha podido escribir en la carpeta de la sesión, así que no se ha cambiado nada."));

    discardPending (session);
    return juce::Result::ok();
}

//==============================================================================
bool Autosave::isCopy (const juce::File& f)
{
    const auto name = f.getFileNameWithoutExtension();

    // Con el nombre de la carpeta no basta: alguien puede llamar asi a la de sus sesiones
    if (f.getParentDirectory() != folderFor (f.getParentDirectory()))
        return false;

    for (int i = name.indexOfChar (' '); i >= 0; i = name.indexOfChar (i + 1, ' '))
        if (dateIn (name.substring (i + 1)))
            return true;

    return false;
}

juce::File Autosave::sessionOf (const juce::File& copy)
{
    const auto name = copy.getFileNameWithoutExtension();

    for (int i = name.indexOfChar (' '); i >= 0; i = name.indexOfChar (i + 1, ' '))
        if (dateIn (name.substring (i + 1)))
            return copy.getParentDirectory().getSiblingFile (name.substring (0, i) + copy.getFileExtension());

    return {};
}

juce::File Autosave::bringOut (const juce::File& copy)
{
    const auto session = sessionOf (copy);
    const auto date = dateIn (copy.getFileNameWithoutExtension().substring (session.getFileNameWithoutExtension().length() + 1));

    if (session == juce::File() || ! date)
        return {};

    const auto target = session.getParentDirectory().getNonexistentChildFile (session.getFileNameWithoutExtension()
                                                                                + date->formatted (" (copia %d-%m %H.%M)"), copy.getFileExtension());
    return copy.copyFileTo (target) ? target : juce::File();
}

} // namespace txs
