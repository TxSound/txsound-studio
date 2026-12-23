#include "TemplateUi.h"

namespace txs::TemplateUi
{

namespace { const char* const profileKey = "txIntakeProfile"; }

void askName (AppContext& ctx, const juce::String& title, const juce::String& text, const juce::String& proposed,
              std::function<bool (const juce::String&, const juce::String&)> exists,
              std::function<juce::Result (const juce::String&, const juce::String&)> save, std::function<void()> onDone)
{
    auto* w = new juce::AlertWindow (title, text, juce::MessageBoxIconType::NoIcon);
    const auto profiles = WorkProfile::names();
    w->addTextEditor ("name", proposed, T ("Nombre"));
    w->addComboBox ("profile", profiles, T ("Perfil"));
    w->getComboBoxComponent ("profile")->setSelectedItemIndex (juce::jmax (0, profiles.indexOf (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().getValue (profileKey), true)));
    w->addButton (T ("Guardar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->setLookAndFeel (&ctx.lnf);

    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, title, exists, save, onDone] (int result)
    {
        if (result != 1) return;

        const auto name = w->getTextEditorContents ("name").trim();
        const auto profile = w->getComboBoxComponent ("profile")->getText();
        auto go = [=]
        {
            if (const auto r = save (profile, name); r.failed())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title, r.getErrorMessage());
            else if (onDone)
                onDone();
        };

        if (UserTemplates::checkName (name).failed() || ! exists (profile, name)) return go();

        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon).withTitle (title)
                                          .withMessage (T ("Ya hay una plantilla «") + name + T ("» en el perfil ") + profile + T (". ¿La cambias por esta?"))
                                          .withButton (T ("Cambiarla")).withButton (T ("Cancelar")),
                                      [go] (int b) { if (b == 1) go(); });
    }), true);
}

void saveSession (AppContext& ctx, std::function<void()> onDone)
{
    if (ctx.edit() == nullptr) return;
    const auto session = ctx.studio.getSessionFile();

    askName (ctx, T ("Guardar como plantilla"), T ("Guarda las pistas, los plugins con sus ajustes, los envíos, las salidas y los niveles. Los clips, los marcadores y la automatización no."),
             session.getFileNameWithoutExtension(),
             [] (const juce::String& p, const juce::String& n) { return UserTemplates::findSession ("perfil:" + p + "/" + n).has_value(); },
             [&ctx, session] (const juce::String& p, const juce::String& n)
             {
                 if (ctx.edit() == nullptr || ctx.studio.getSessionFile() != session) return juce::Result::fail (T ("La sesión ya no está abierta."));
                 return UserTemplates::saveSession (*ctx.edit(), p, n);
             }, std::move (onDone));
}

} // namespace txs::TemplateUi
