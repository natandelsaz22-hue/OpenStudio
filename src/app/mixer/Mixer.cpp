#include "Mixer.h"

namespace openstudio
{
namespace
{
    juce::String text (const char* utf8)    { return juce::String::fromUTF8 (utf8); }
}

/** Un canal: nombre, panorama, volumen con medidor, silenciar y solo. */
class ChannelStrip : public juce::Component
{
public:
    ChannelStrip (Session& s, int channelIndex) : session (s), channel (channelIndex)
    {
        const bool isMaster = channel == Session::masterChannel;

        name.setJustificationType (juce::Justification::centred);
        name.setMinimumHorizontalScale (0.7f);
        name.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (name);

        for (auto* slider : { &pan, &fader })
        {
            slider->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            slider->setDoubleClickReturnValue (true, 0.0);
            slider->setPopupDisplayEnabled (true, false, nullptr);
            slider->setWantsKeyboardFocus (false);
        }

        pan.setSliderStyle (juce::Slider::LinearHorizontal);
        pan.setRange (-1.0, 1.0, 0.01);
        pan.setTooltip ("Izquierda / derecha (doble clic: centro)");
        pan.textFromValueFunction = [] (double v)
        {
            const auto percent = juce::roundToInt (std::abs (v) * 100.0);
            return percent == 0 ? juce::String ("Centro") : juce::String (percent) + (v < 0 ? "% izq." : "% der.");
        };
        pan.onValueChange = [this] { session.setTrackPan (channel, (float) pan.getValue()); };

        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setRange (Session::minVolumeDb, Session::maxVolumeDb, 0.1);
        fader.setSkewFactorFromMidPoint (-12.0);
        fader.setTextValueSuffix (" dB");
        fader.onValueChange = [this]
        {
            if (channel == Session::masterChannel)
                session.setVolumeDb ((float) fader.getValue());
            else
                session.setTrackVolumeDb (channel, (float) fader.getValue());
        };
        addAndMakeVisible (fader);

        if (! isMaster)
        {
            addAndMakeVisible (pan);

            for (auto* button : { &mute, &solo })
            {
                button->setWantsKeyboardFocus (false);
                button->setColour (juce::TextButton::textColourOnId, juce::Colours::black);
                addAndMakeVisible (button);
            }

            mute.setColour (juce::TextButton::buttonOnColourId, theme::accent);
            solo.setColour (juce::TextButton::buttonOnColourId, theme::good);
            mute.onClick = [this] { session.setTrackMuted (channel, ! session.trackMuted (channel)); refresh (false); };
            solo.onClick = [this] { session.setTrackSolo (channel, ! session.trackSolo (channel)); refresh (false); };
        }
    }

    void refresh (bool isSelected, float masterLevelDb = -100.0f)
    {
        const bool isMaster = channel == Session::masterChannel;
        const auto effects = session.numEffects (channel);
        const auto label = (isMaster ? juce::String ("General") : session.trackName (channel))
                               + (effects > 0 ? "\n" + juce::String (effects) + " ef." : juce::String());
        name.setText (label, juce::dontSendNotification);

        if (! fader.isMouseButtonDown())
            fader.setValue (isMaster ? session.volumeDb() : session.trackVolumeDb (channel), juce::dontSendNotification);

        if (! isMaster)
        {
            if (! pan.isMouseButtonDown())
                pan.setValue (session.trackPan (channel), juce::dontSendNotification);

            mute.setToggleState (session.trackMuted (channel), juce::dontSendNotification);
            solo.setToggleState (session.trackSolo (channel), juce::dontSendNotification);
        }

        // El medidor sube de golpe y baja poco a poco.
        const auto now = isMaster ? masterLevelDb : session.readTrackLevelDb (channel);
        level = juce::jmax (now, level - 1.5f);

        if (selected != isSelected)
            selected = isSelected;

        repaint();
    }

    std::function<void()> onSelect;

    void mouseDown (const juce::MouseEvent&) override    { if (onSelect) onSelect(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (selected ? theme::clip : theme::panel);
        g.setColour (theme::background);
        g.drawRect (getLocalBounds());
        g.setColour (juce::Colours::black);
        g.fillRect (meterArea);
        const auto amount = juce::jlimit (0.0f, 1.0f, (level + 60.0f) / 60.0f);
        g.setColour (level > -1.0f ? theme::danger : theme::good);
        g.fillRect (meterArea.withTrimmedTop (juce::roundToInt ((1.0f - amount) * (float) meterArea.getHeight())));
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (6, 4);
        name.setBounds (area.removeFromTop (34));
        pan.setBounds (area.removeFromTop (22));
        auto buttons = area.removeFromBottom (24);
        mute.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (2, 0));
        solo.setBounds (buttons.reduced (2, 0));
        area.reduce (0, 4);
        meterArea = area.removeFromRight (20).reduced (6, 6);
        fader.setBounds (area);
    }

private:
    Session& session;
    const int channel;
    juce::Label name;
    juce::Slider pan, fader;
    juce::TextButton mute { "M" }, solo { "S" };
    juce::Rectangle<int> meterArea;
    float level = -100.0f;
    bool selected = false;
};

/** Un efecto con sus controles. */
class EffectCard : public juce::Component
{
public:
    EffectCard (Session& s, int channelIndex, int effectIndex)
        : session (s), channel (channelIndex), index (effectIndex), type (s.effectType (channelIndex, effectIndex))
    {
        enabled.setButtonText (effectNames()[(int) type]);
        enabled.setTooltip ("Activar o desactivar este efecto");
        enabled.setWantsKeyboardFocus (false);
        enabled.onClick = [this] { session.setEffectEnabled (channel, index, enabled.getToggleState()); };
        addAndMakeVisible (enabled);

        remove.setButtonText ("Quitar");
        remove.setWantsKeyboardFocus (false);
        // Se aplaza: quitar el efecto destruye esta tarjeta.
        remove.onClick = [this]
        {
            juce::MessageManager::callAsync ([&target = session, c = channel, i = index,
                                              safe = juce::Component::SafePointer<EffectCard> (this)]
            {
                if (safe != nullptr)
                    target.removeEffect (c, i);
            });
        };
        addAndMakeVisible (remove);

        const auto& params = effectParams (type);

        for (int p = 0; p < (int) params.size(); ++p)
        {
            const auto& info = params[(size_t) p];
            auto* label = labels.add (new juce::Label ({}, info.name));
            addAndMakeVisible (label);

            if (info.choices.isEmpty())
            {
                auto* slider = new juce::Slider();
                controls.add (slider);
                slider->setSliderStyle (juce::Slider::LinearHorizontal);
                slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 76, 20);
                slider->setRange (info.min, info.max, info.step);
                slider->setDoubleClickReturnValue (true, info.initial);
                slider->setTextValueSuffix (info.suffix);
                slider->setWantsKeyboardFocus (false);
                slider->setScrollWheelEnabled (false);      // la rueda desplaza la lista

                // Todo un arrastre es un solo paso de "deshacer".
                slider->onDragStart = [this] { dragging = true; started = false; };
                slider->onDragEnd = [this] { dragging = false; };
                slider->onValueChange = [this, slider, p]
                {
                    session.setEffectValue (channel, index, p, (float) slider->getValue(), ! dragging || ! started);
                    started = true;
                };
                addAndMakeVisible (slider);
            }
            else
            {
                auto* box = new juce::ComboBox();
                controls.add (box);
                box->addItemList (info.choices, 1);
                box->setWantsKeyboardFocus (false);
                box->setScrollWheelEnabled (false);
                box->onChange = [this, box, p] { session.setEffectValue (channel, index, p, (float) (box->getSelectedId() - 1)); };
                addAndMakeVisible (box);
            }
        }

        refresh();
    }

    void refresh()
    {
        enabled.setToggleState (session.effectEnabled (channel, index), juce::dontSendNotification);

        for (int p = 0; p < controls.size(); ++p)
        {
            const auto value = session.effectValue (channel, index, p);

            if (auto* slider = dynamic_cast<juce::Slider*> (controls[p]); slider != nullptr && ! slider->isMouseButtonDown (true))
                slider->setValue (value, juce::dontSendNotification);
            else if (auto* box = dynamic_cast<juce::ComboBox*> (controls[p]); box != nullptr && ! box->isPopupActive())
                box->setSelectedId (juce::roundToInt (value) + 1, juce::dontSendNotification);
        }
    }

    int preferredHeight() const    { return 36 + controls.size() * 26 + 6; }

    void paint (juce::Graphics& g) override
    {
        g.setColour (theme::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (8, 4);
        auto top = area.removeFromTop (26);
        remove.setBounds (top.removeFromRight (72).reduced (0, 2));
        enabled.setBounds (top);
        area.removeFromTop (4);

        for (int p = 0; p < controls.size(); ++p)
        {
            auto row = area.removeFromTop (26);
            labels[p]->setBounds (row.removeFromLeft (106));
            controls[p]->setBounds (row.reduced (0, 2));
        }
    }

private:
    Session& session;
    const int channel, index;
    const EffectType type;
    bool dragging = false, started = false;
    juce::ToggleButton enabled;
    juce::TextButton remove;
    juce::OwnedArray<juce::Label> labels;
    juce::OwnedArray<juce::Component> controls;
};

//==============================================================================
Mixer::Mixer (Session& s) : session (s)
{
    auto button = [this] (juce::TextButton& b, const char* label, std::function<void()> action)
    {
        b.setButtonText (text (label));
        b.onClick = std::move (action);
        b.setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    };

    button (addEffect, "+ Efecto", [this] { chooseEffect(); });
    button (presets, "Preajustes de voz", [this] { choosePreset(); });
    button (close, "Cerrar", [this] { if (onClose) onClose(); });

    title.setText ("Mezclador", juce::dontSendNotification);
    empty.setText (text ("Sin efectos. Pulsa «+ Efecto»."), juce::dontSendNotification);
    empty.setJustificationType (juce::Justification::centredTop);
    empty.setColour (juce::Label::textColourId, theme::dimText);
    addAndMakeVisible (title);
    addAndMakeVisible (effectsTitle);

    stripView.setViewedComponent (&stripHolder, false);
    stripView.setScrollBarsShown (false, true);
    cardView.setViewedComponent (&cardHolder, false);
    cardView.setScrollBarsShown (true, false);
    addAndMakeVisible (stripView);
    addAndMakeVisible (cardView);
    cardHolder.addChildComponent (empty);

    master = std::make_unique<ChannelStrip> (session, Session::masterChannel);
    master->onSelect = [this] { select (Session::masterChannel); };
    addAndMakeVisible (*master);
}

Mixer::~Mixer() = default;

void Mixer::select (int channel)
{
    selected = channel;
    refresh();
}

void Mixer::rebuildStrips()
{
    strips.clear();

    for (int i = 0; i < session.numTracks(); ++i)
    {
        auto* strip = strips.add (new ChannelStrip (session, i));
        strip->onSelect = [this, i] { select (i); };
        stripHolder.addAndMakeVisible (strip);
    }

    resized();
}

juce::String Mixer::cardsKey() const
{
    juce::String key (selected);

    for (int i = 0; i < session.numEffects (selected); ++i)
        key << ':' << (int) session.effectType (selected, i);

    return key;
}

void Mixer::rebuildCards()
{
    cards.clear();

    for (int i = 0; i < session.numEffects (selected); ++i)
        cardHolder.addAndMakeVisible (cards.add (new EffectCard (session, selected, i)));

    empty.setVisible (cards.isEmpty());
    layoutCards();
}

void Mixer::layoutCards()
{
    const auto width = juce::jmax (100, cardView.getWidth() - cardView.getScrollBarThickness() - 4);
    int y = 0;

    for (auto* card : cards)
    {
        card->setBounds (0, y, width, card->preferredHeight());
        y += card->preferredHeight() + 6;
    }

    empty.setBounds (0, 20, width, 24);
    cardHolder.setSize (width, juce::jmax (y, cardView.getHeight()));
}

void Mixer::refresh()
{
    if (strips.size() != session.numTracks())
        rebuildStrips();

    if (selected >= session.numTracks())
        selected = 0;

    for (int i = 0; i < strips.size(); ++i)
        strips[i]->refresh (i == selected);

    // El nivel general ya lo lee la barra de arriba; aqui se muestra la misma lectura.
    master->refresh (selected == Session::masterChannel, session.lastOutputLevelDb());

    if (const auto key = cardsKey(); key != shownCards)
    {
        shownCards = key;
        rebuildCards();
    }

    for (auto* card : cards)
        card->refresh();

    const bool isMaster = selected == Session::masterChannel;
    effectsTitle.setText ("Efectos: " + (isMaster ? juce::String ("General") : session.trackName (selected)),
                          juce::dontSendNotification);
    addEffect.setEnabled (! session.isRecording() && session.numEffects (selected) < 8);
    presets.setEnabled (! session.isRecording() && ! isMaster && session.trackInstrument (selected) < 0);
}

void Mixer::chooseEffect()
{
    juce::PopupMenu menu;
    const auto names = effectNames();

    for (int i = 0; i < names.size(); ++i)
        menu.addItem (i + 1, names[i]);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (addEffect),
                        [safe = juce::Component::SafePointer<Mixer> (this), channel = selected] (int chosen)
                        {
                            if (safe != nullptr && chosen > 0)
                            {
                                safe->session.addEffect (channel, (EffectType) (chosen - 1));
                                safe->refresh();
                            }
                        });
}

void Mixer::choosePreset()
{
    juce::PopupMenu menu;
    menu.addSectionHeader (text ("Sustituye los efectos de la pista"));
    const auto names = vocalPresetNames();

    for (int i = 0; i < names.size(); ++i)
        menu.addItem (i + 1, names[i]);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (presets),
                        [safe = juce::Component::SafePointer<Mixer> (this), channel = selected] (int chosen)
                        {
                            if (safe != nullptr && chosen > 0)
                            {
                                safe->session.applyVocalPreset (channel, (VocalPreset) (chosen - 1));
                                safe->shownCards.clear();      // mismos tipos pueden traer otros valores
                                safe->refresh();
                            }
                        });
}

void Mixer::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
    g.setColour (theme::panel);
    g.fillRect (0, 0, getWidth(), toolbarHeight);
    g.setColour (theme::accent);
    g.fillRect (0, 0, getWidth(), 2);
}

void Mixer::resized()
{
    auto area = getLocalBounds();
    auto tools = area.removeFromTop (toolbarHeight).reduced (10, 5);
    close.setBounds (tools.removeFromRight (80));
    title.setBounds (tools.removeFromLeft (120));

    auto right = area.removeFromRight (effectsWidth);
    auto rightTools = tools;
    rightTools.setLeft (right.getX());
    effectsTitle.setBounds (rightTools.removeFromLeft (112));
    addEffect.setBounds (rightTools.removeFromLeft (80));
    rightTools.removeFromLeft (4);
    presets.setBounds (rightTools.removeFromLeft (juce::jmin (150, rightTools.getWidth() - 6)));
    cardView.setBounds (right.reduced (6, 6));

    master->setBounds (area.removeFromRight (stripWidth));
    stripView.setBounds (area);
    const auto height = area.getHeight() - stripView.getScrollBarThickness();
    stripHolder.setSize (juce::jmax (area.getWidth(), strips.size() * stripWidth), height);

    for (int i = 0; i < strips.size(); ++i)
        strips[i]->setBounds (i * stripWidth, 0, stripWidth, height);

    layoutCards();
}
}
