#include "PluginScan.h"
#include "QuietErrors.h"
#include "ui/Text.h"

using tx::T;

namespace txs
{

namespace
{
juce::AudioPluginFormat* vst3 (te::Engine& e)
{
    for (auto f : e.getPluginManager().pluginFormatManager.getFormats())
        if (f->getName() == "VST3") return f;

    return nullptr;
}

const char* const foldersKey = "txPluginFolders";
} // namespace

PluginScan::PluginScan (te::Engine& e) : juce::Thread ("TxSound plugins"), engine (e)
{
    look = [this] (const juce::String& file, juce::OwnedArray<juce::PluginDescription>& found)
    {
        // Va por el proceso aparte de Tracktion, que repite una vez si se cierra. Si no vale, JUCE lo apunta en su lista negra
        auto& known = engine.getPluginManager().knownPluginList;
        auto* f = vst3 (engine);
        if (f == nullptr) return true;
        known.removeFromBlacklist (file);
        QuietErrors::apply();                       // por si un plugin ya cargado lo ha cambiado
        known.scanAndAddFile (file, false, found, *f);
        const bool answered = ! known.getBlacklistedFiles().contains (file);
        known.removeFromBlacklist (file);           // la lista de desactivados es la nuestra
        return answered;
    };
}

PluginScan::~PluginScan()
{
    onProgress = nullptr;
    onFinished = nullptr;
    cancel();
    stopThread (10000);
}

juce::FileSearchPath PluginScan::folders (te::Engine& e)
{
    const auto s = e.getPropertyStorage().getPropertiesFile().getValue (foldersKey);
    auto* f = vst3 (e);
    return s.isNotEmpty() ? juce::FileSearchPath (s) : f != nullptr ? f->getDefaultLocationsToSearch() : juce::FileSearchPath();
}

void PluginScan::setFolders (te::Engine& e, const juce::FileSearchPath& p)
{
    e.getPropertyStorage().getPropertiesFile().setValue (foldersKey, p.toString());
}

void PluginScan::adoptOldFailures (te::Engine& e)
{
    auto& known = e.getPluginManager().knownPluginList;

    for (auto& file : juce::StringArray (known.getBlacklistedFiles()))
    {
        if (juce::File::isAbsolutePath (file) && juce::File (file).exists() && ! PluginShelf::isDisabled (e, file))
            PluginShelf::disableFile (e, file, PluginShelf::Why::crashed);

        known.removeFromBlacklist (file);
    }
}

void PluginScan::start (bool everything, juce::StringArray only)
{
    if (isRunning()) return;

    all = everything || ! only.isEmpty();
    result = {};
    bad.clear();
    stop = Stop::no;
    total = done = 0;
    files = std::move (only);
    since = juce::Time::getMillisecondCounter();

    if (files.isEmpty())
        if (auto* f = vst3 (engine))
        {
            // Los que ya no estan en el disco, fuera
            auto& known = engine.getPluginManager().knownPluginList;
            for (auto& d : known.getTypes())
                if (d.pluginFormatName == "VST3" && ! f->doesPluginStillExist (d)) known.removeType (d);

            for (auto& file : f->searchPathsForPlugins (folders (engine), true, false))
                if (! PluginShelf::isDisabled (engine, file)) files.addIfNotAlreadyThere (file);
        }

    total = files.size();
    startThread();
    startTimerHz (10);
}

void PluginScan::abort (Stop why)
{
    auto expected = Stop::no;
    if (isRunning() && stop.compare_exchange_strong (expected, why))
        engine.getPluginManager().abortCurrentPluginScan();
}

void PluginScan::skip()     { abort (Stop::skipped); }

void PluginScan::cancel()
{
    signalThreadShouldExit();
    abort (Stop::cancelled);
}

juce::String PluginScan::current() const
{
    const juce::ScopedLock l (lock);
    return now;
}

void PluginScan::run()
{
    auto& known = engine.getPluginManager().knownPluginList;
    juce::StringArray before;
    for (auto& d : known.getTypes()) before.add (d.createIdentifierString());

    for (auto& file : files)
    {
        if (threadShouldExit()) break;

        // Los conocidos que no han cambiado se saltan
        bool fresh = ! all;
        if (fresh)
        {
            const auto types = known.getTypes();
            const auto it = std::find_if (types.begin(), types.end(), [&file] (auto& d) { return d.fileOrIdentifier == file; });
            fresh = it != types.end() && ! vst3 (engine)->pluginNeedsRescanning (*it);
        }

        if (! fresh)
        {
            {
                const juce::ScopedLock l (lock);
                now = PluginShelf::nameOf (file);
            }

            since = juce::Time::getMillisecondCounter();
            juce::OwnedArray<juce::PluginDescription> found;
            const bool answered = look (file, found);
            const auto why = stop.load();

            if (answered)
            {
                for (auto* d : found)
                    if (! before.contains (d->createIdentifierString())) result.found.addIfNotAlreadyThere (d->name);
            }
            else if (why != Stop::cancelled && ! threadShouldExit())
            {
                // Sus datos de antes ya no valen
                for (auto& d : known.getTypes()) if (d.fileOrIdentifier == file) known.removeType (d);
                bad.emplace_back (file, why == Stop::hung ? PluginShelf::Why::hung : why == Stop::skipped ? PluginShelf::Why::skipped : PluginShelf::Why::crashed);
            }

            // Tras parar uno hace falta un proceso nuevo, y que se olvide la orden de parar
            if (why != Stop::no)
            {
                known.scanFinished();
                if (why != Stop::cancelled) stop = Stop::no;
            }
        }

        ++done;
    }

    known.scanFinished();
}

void PluginScan::timerCallback()
{
    if (isRunning())
    {
        if (secondsOnThis() >= limitSeconds) abort (Stop::hung);
        if (onProgress) onProgress();
        return;
    }

    stopTimer();

    for (auto& [file, why] : bad)
    {
        PluginShelf::disableFile (engine, file, why);
        result.failed.push_back (PluginShelf::disabled (engine).back());
    }

    result.cancelled = stop == Stop::cancelled;
    if (onProgress) onProgress();
    if (onFinished) onFinished (Result (result));       // puede borrarnos
}

} // namespace txs
