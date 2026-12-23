#include "SaveAs.h"

namespace txs::SaveAs
{
namespace
{
void tell (const juce::String& text)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, T ("Guardar sesión como"), text);
}

/** Copia el audio con barra de progreso y, al acabar, abre la sesion nueva. */
struct Job : public juce::ThreadWithProgressWindow
{
    Job (AppContext& c, juce::String n, const juce::File& f, std::function<void()> d)
        : ThreadWithProgressWindow (T ("Guardar sesión como"), true, true, 10000, T ("Cancelar")),
          ctx (c), name (std::move (n)), session (c.studio.getSessionFile()), folder (f), onDone (std::move (d))
    {
        setStatusMessage (T ("Copiando el audio y el vídeo de la sesión…"));
    }

    void run() override
    {
        result = StudioEngine::copySessionFiles (session.getParentDirectory(), folder, [this] (double p) { setProgress (p); return ! threadShouldExit(); });
    }

    void threadComplete (bool cancelled) override
    {
        const std::unique_ptr<Job> self (this);

        if (cancelled || ctx.studio.getSessionFile() != session)
        {
            if (result.wasOk()) folder.deleteRecursively();         // acabo justo al cancelar: la carpeta la ha creado esta copia
            return;
        }

        if (result.wasOk())
            result = ctx.studio.saveSessionAs (name, folder);

        if (result.failed()) tell (result.getErrorMessage());
        else if (onDone)     onDone();
    }

    AppContext& ctx;
    const juce::String name;
    const juce::File session, folder;
    std::function<void()> onDone;
    juce::Result result { juce::Result::ok() };
};

void save (AppContext& ctx, const juce::String& name, const juce::File& folder, std::function<void()> onDone)
{
    if (auto r = ctx.studio.canSaveAs (name, folder); r.failed())
        return tell (r.getErrorMessage());

    if (folder != ctx.studio.getSessionFile().getParentDirectory())
    {
        (new Job (ctx, name, folder, std::move (onDone)))->launchThread();
        return;
    }

    if (auto r = ctx.studio.saveSessionAs (name, folder); r.failed()) tell (r.getErrorMessage());
    else if (onDone)                                                  onDone();
}
}

void ask (AppContext& ctx, std::function<void()> onDone)
{
    if (ctx.edit() == nullptr)
        return;

    const auto session = ctx.studio.getSessionFile();
    auto* w = new juce::AlertWindow (T ("Guardar sesión como"), T ("Sigues trabajando en la nueva. La de ahora se queda como estaba la última vez que se guardó."),
                                     juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", session.getParentDirectory().getNonexistentChildFile (session.getFileNameWithoutExtension(), session.getFileExtension(), false).getFileNameWithoutExtension(), "Nombre");
    w->addComboBox ("where", { T ("En la misma carpeta: comparten el audio"), T ("En una carpeta nueva, con el audio copiado"), T ("En otro sitio o disco, con el audio copiado…") }, T ("Dónde"));
    w->addButton (T ("Guardar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->setLookAndFeel (&ctx.lnf);

    w->enterModalState (true, juce::ModalCallbackFunction::create ([&ctx, w, session, onDone] (int result)
    {
        if (result != 1 || ctx.edit() == nullptr || ctx.studio.getSessionFile() != session)
            return;

        const auto name = w->getTextEditorContents ("name").trim();
        const auto legal = juce::File::createLegalFileName (name);
        const int where = w->getComboBoxComponent ("where")->getSelectedItemIndex();

        if (where == 0 || legal.isEmpty())
            return save (ctx, name, session.getParentDirectory(), onDone);

        if (where == 1)
            return save (ctx, name, StudioEngine::getSessionsFolder().getChildFile (legal), onDone);

        auto chooser = std::make_shared<juce::FileChooser> (T ("Dónde crear la carpeta «") + legal + T ("»"), StudioEngine::getSessionsFolder());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [&ctx, chooser, session, name, legal, onDone] (const juce::FileChooser& fc)
        {
            if (fc.getResult().isDirectory() && ctx.edit() != nullptr && ctx.studio.getSessionFile() == session)
                save (ctx, name, fc.getResult().getChildFile (legal), onDone);
        });
    }), true);
}

} // namespace txs::SaveAs
