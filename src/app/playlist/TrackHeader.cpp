#include "TrackHeader.h"

namespace openstudio
{
TrackHeader::TrackHeader (Session& s, int trackIndex) : session (s), index (trackIndex)
{
    name.setEditable (false, true);
    name.setTooltip (juce::String::fromUTF8 ("Doble clic para cambiar el nombre"));
    name.onTextChange = [this] { session.setTrackName (index, name.getText().trim()); refresh(); };
    addAndMakeVisible (name);

    auto setup = [this] (juce::TextButton& button, const char* help, juce::Colour on)
    {
        button.setTooltip (juce::String::fromUTF8 (help));
        button.setColour (juce::TextButton::buttonOnColourId, on);
        button.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        button.setWantsKeyboardFocus (false);
        addAndMakeVisible (button);
    };

    setup (mute, "Silenciar pista", theme::accent);
    setup (solo, "Escuchar solo esta pista", theme::good);
    setup (arm, "Grabar en esta pista", theme::danger);
    setup (remove, "Borrar pista (se puede deshacer)", theme::danger);

    mute.onClick = [this] { session.setTrackMuted (index, ! session.trackMuted (index)); refresh(); };
    solo.onClick = [this] { session.setTrackSolo (index, ! session.trackSolo (index)); refresh(); };
    arm.onClick = [this] { session.setArmedTrack (index); };
    remove.onClick = [this] { if (onDelete) onDelete(); };

    volume.setSliderStyle (juce::Slider::LinearHorizontal);
    volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    volume.setRange (Session::minVolumeDb, Session::maxVolumeDb, 0.1);
    volume.setDoubleClickReturnValue (true, 0.0);
    volume.setPopupDisplayEnabled (true, false, nullptr);
    volume.setTextValueSuffix (" dB");
    volume.setWantsKeyboardFocus (false);
    volume.onValueChange = [this] { session.setTrackVolumeDb (index, (float) volume.getValue()); };
    addAndMakeVisible (volume);

    instrument.addItemList (InstrumentPlugin::names(), 1);
    instrument.setTooltip ("Instrumento de la pista");
    instrument.setWantsKeyboardFocus (false);
    instrument.onChange = [this]
    {
        session.setTrackInstrument (index, (InstrumentPlugin::Kind) (instrument.getSelectedId() - 1));
        refresh();
    };
    addChildComponent (instrument);

    refresh();
}

void TrackHeader::refresh()
{
    if (! name.isBeingEdited())
        name.setText (session.trackName (index), juce::dontSendNotification);

    mute.setToggleState (session.trackMuted (index), juce::dontSendNotification);
    solo.setToggleState (session.trackSolo (index), juce::dontSendNotification);
    arm.setToggleState (session.armedTrack() == index, juce::dontSendNotification);
    arm.setEnabled (! session.isRecording());

    const auto kind = session.trackInstrument (index);
    instrument.setVisible (kind >= 0);
    instrument.setEnabled (! session.isRecording());

    if (kind >= 0 && ! instrument.isPopupActive())
        instrument.setSelectedId (kind + 1, juce::dontSendNotification);
    remove.setEnabled (session.numTracks() > 1 && ! session.isRecording());

    if (! volume.isMouseButtonDown())
        volume.setValue (session.trackVolumeDb (index), juce::dontSendNotification);
}

void TrackHeader::paint (juce::Graphics& g)
{
    g.fillAll (theme::panel);
    g.setColour (theme::background);
    g.fillRect (getLocalBounds().removeFromBottom (1));
}

void TrackHeader::resized()
{
    auto area = getLocalBounds().reduced (6, 5);
    auto top = area.removeFromTop (22);
    remove.setBounds (top.removeFromRight (24));
    name.setBounds (top);
    area.removeFromTop (4);
    auto row = area.removeFromTop (22);

    for (auto* b : { &mute, &solo, &arm })
    {
        b->setBounds (row.removeFromLeft (30));
        row.removeFromLeft (4);
    }

    instrument.setBounds (row);

    area.removeFromTop (3);
    volume.setBounds (area);
}
}
