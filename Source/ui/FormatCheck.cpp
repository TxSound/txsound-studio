#include "FormatCheck.h"
#include "Notice.h"
#include "engine/ClipFormat.h"

namespace txs::FormatCheck
{

static const char* policyKey = "txImportFormat";

Policy policy (te::Engine& e)
{
    const auto s = e.getPropertyStorage().getPropertiesFile().getValue (policyKey);
    return s == "convert" ? Policy::convert : s == "keep" ? Policy::keep : Policy::ask;
}

void setPolicy (te::Engine& e, Policy p)
{
    e.getPropertyStorage().getPropertiesFile().setValue (policyKey, p == Policy::convert ? "convert" : p == Policy::keep ? "keep" : "ask");
}

Ids clipsNow (te::Edit& e)
{
    Ids ids;
    for (auto t : te::getAudioTracks (e)) for (auto c : t->getClips()) ids.insert (c->itemID.getRawID());
    return ids;
}

static ClipOps::Clips clipsOf (te::Edit& e, const Ids& ids)
{
    ClipOps::Clips list;
    for (auto t : te::getAudioTracks (e)) for (auto c : t->getClips()) if (ids.count (c->itemID.getRawID()) > 0) list.add (c);
    return list;
}

juce::String describe (te::Edit& e, const juce::Array<juce::File>& files)
{
    juce::String s;

    for (int i = 0; i < files.size() && i < 6; ++i)
        if (const auto f = SessionFormat::of (e.engine, files[i]))
            s << "\n" << files[i].getFileName() << ": " << SessionFormat::describe (*f);

    if (files.size() > 6) s << "\n" << T ("…y ") << files.size() - 6 << T (" más.");
    return s;
}

namespace
{
    struct Job : public juce::ThreadWithProgressWindow
    {
        Job (AppContext& c, te::Edit& e, juce::Array<juce::File> f, Ids i)
            : ThreadWithProgressWindow (T ("Convirtiendo al formato de la sesión"), true, true, 10000, T ("Cancelar")),
              ctx (c), files (std::move (f)), ids (std::move (i)), session (c.studio.getSessionFile()),
              folder (ClipFormat::audioFolderOf (e)), format (SessionFormat::of (e))
        {
            if (format.bits == 0) format.bits = 24;
        }

        void run() override
        {
            for (int i = 0; i < files.size() && result.wasOk(); ++i)
            {
                setStatusMessage (files[i].getFileName());
                juce::File made;
                result = SessionFormat::convert (ctx.studio.getEngine(), files[i], folder, format, made, [&] (double p)
                {
                    setProgress ((i + p) / files.size());
                    return ! threadShouldExit();
                });
                if (result.wasOk()) copies[files[i].getFullPathName()] = made;
            }
        }

        void threadComplete (bool cancelled) override
        {
            const std::unique_ptr<Job> self (this);
            auto e = ctx.edit();

            if (cancelled || e == nullptr || ctx.studio.getSessionFile() != session)
                return;                     // lo importado se queda tal cual

            if (result.wasOk())
                result = SessionFormat::replace (*e, clipsOf (*e, ids), copies);

            if (result.failed())
                txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Convertir al formato de la sesión"),
                             result.getErrorMessage() + T ("\n\nLo importado se queda como estaba y suena bien."));
        }

        AppContext& ctx;
        const juce::Array<juce::File> files;
        const Ids ids;
        const juce::File session, folder;
        SessionFormat::Format format;
        std::map<juce::String, juce::File> copies;
        juce::Result result { juce::Result::ok() };
    };
}

void afterImport (AppContext& ctx, const Ids& before)
{
    auto e = ctx.edit();
    if (e == nullptr) return;

    Ids fresh;
    for (auto id : clipsNow (*e)) if (before.count (id) == 0) fresh.insert (id);

    const auto files = SessionFormat::different (*e, clipsOf (*e, fresh));
    const auto what = policy (e->engine);

    if (files.isEmpty() || what == Policy::keep)
        return;

    auto convert = [&ctx, files, fresh, session = ctx.studio.getSessionFile()]
    {
        if (auto now = ctx.edit(); now != nullptr && ctx.studio.getSessionFile() == session)
            (new Job (ctx, *now, files, fresh))->launchThread();        // se borra solo al terminar
    };

    if (what == Policy::convert)
        return convert();

    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon).withTitle (T ("El formato no es el de la sesión"))
                                      .withMessage (T ("La sesión va a ") + SessionFormat::describe (SessionFormat::of (*e)) + T (" y esto no:\n") + describe (*e, files)
                                                      + T ("\n\nSuena bien igualmente, con su duración y su tono. Si quieres, Studio lo cambia por una copia convertida; "
                                                           "el original no se toca.\n\nPara que no pregunte: Ajustes > Audio."))
                                      .withButton (T ("Convertir una copia")).withButton (T ("Dejarlo como está")),
                                  [convert] (int button) { if (button == 1) convert(); });
}

} // namespace txs::FormatCheck
