#include "SoundCard.h"
#include "ui/Text.h"

namespace txs::SoundCard
{

static std::unique_ptr<juce::XmlElement> chosen (te::Engine& e)
{
    return e.getPropertyStorage().getXmlProperty (te::SettingID::audio_device_setup);
}

bool isGenericAsio (const juce::String& name)
{
    for (auto* s : { "ASIO4ALL", "FlexASIO", "Generic", "Realtek", "ASIO2WASAPI", "FL Studio", "WineASIO", "MAGIX", "Voicemeeter", "JackRouter", "ASIO DirectX", "ASIO Multimedia" })
        if (name.containsIgnoreCase (s))
            return true;

    return false;
}

juce::StringArray byPreference (const juce::StringArray& names)
{
    juce::StringArray first, last;
    for (auto& n : names) (isGenericAsio (n) ? last : first).add (n);

    // ASIO4ALL, detras de los demas genericos
    std::stable_partition (last.begin(), last.end(), [] (const juce::String& n) { return ! n.containsIgnoreCase ("ASIO4ALL"); });
    first.addArray (last);
    return first;
}

static bool openAsio (juce::AudioDeviceManager& dm, const juce::String& name)
{
    dm.setCurrentAudioDeviceType ("ASIO", false);
    if (dm.getCurrentAudioDeviceType() != "ASIO") return false;
    auto setup = dm.getAudioDeviceSetup();
    setup.inputDeviceName = setup.outputDeviceName = name;
    setup.useDefaultInputChannels = setup.useDefaultOutputChannels = true;
    setup.sampleRate = 0.0;         // la que tenga puesta
    setup.bufferSize = 0;
    return dm.setAudioDeviceSetup (setup, false).isEmpty() && dm.getCurrentAudioDevice() != nullptr;
}

void afterStart (te::Engine& e)
{
    if (chosen (e) != nullptr)
        return;

    auto& dm = e.getDeviceManager().deviceManager;
    juce::StringArray asio;

    for (auto* t : dm.getAvailableDeviceTypes())
        if (t->getTypeName() == "ASIO")
            asio = byPreference (t->getDeviceNames());

    if (asio.isEmpty())
        return;

    const auto type = dm.getCurrentAudioDeviceType();
    const auto setup = dm.getAudioDeviceSetup();
    const bool windowsWorks = dm.getCurrentAudioDevice() != nullptr;

    for (auto& name : asio)
    {
        if (windowsWorks && isGenericAsio (name))
            break;                  // antes que uno generico, la de Windows

        if (openAsio (dm, name))
            return;
    }

    dm.setCurrentAudioDeviceType (type, false);
    dm.setAudioDeviceSetup (setup, false);
}

juce::String missing (te::Engine& e)
{
    if (e.getDeviceManager().isHostedAudioDeviceInterfaceInUse() || e.getDeviceManager().deviceManager.getCurrentAudioDevice() != nullptr)
        return {};

    const auto x = chosen (e);
    if (x == nullptr) return {};

    for (auto* a : { "audioDeviceName", "audioOutputDeviceName", "audioInputDeviceName" })
        if (const auto name = x->getStringAttribute (a); name.isNotEmpty())
            return name;

    return {};
}

bool retry (te::Engine& e)
{
    const auto x = chosen (e);
    if (x == nullptr) return false;

    auto& dm = e.getDeviceManager().deviceManager;

    for (auto* t : dm.getAvailableDeviceTypes())
        if (t->getTypeName() == x->getStringAttribute ("deviceType"))
            t->scanForDevices();

    const int n = te::DeviceManager::defaultNumChannelsToOpen;
    dm.initialise (n, n, x.get(), false);
    e.getDeviceManager().rescanWaveDeviceList();
    return dm.getCurrentAudioDevice() != nullptr;
}

} // namespace txs::SoundCard
