#pragma once

#include "Session.h"
#include "../shell/Theme.h"

namespace openstudio
{
class ChannelStrip;
class EffectCard;

/** Mezclador: a la izquierda un canal por pista y la salida general; a la derecha,
    los efectos del canal elegido. */
class Mixer : public juce::Component
{
public:
    explicit Mixer (Session&);
    ~Mixer() override;

    std::function<void()> onClose;
    void refresh();                      // unas 30 veces por segundo

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int toolbarHeight = 36, stripWidth = 92, effectsWidth = 430;

    void rebuildStrips();
    void rebuildCards();
    void layoutCards();
    void select (int channel);
    void chooseEffect();
    void choosePreset();
    juce::String cardsKey() const;

    Session& session;
    int selected = 0;
    juce::String shownCards;

    juce::Label title, effectsTitle, empty;
    juce::TextButton close, addEffect, presets;
    juce::Viewport stripView, cardView;
    juce::Component stripHolder, cardHolder;
    juce::OwnedArray<ChannelStrip> strips;
    std::unique_ptr<ChannelStrip> master;
    juce::OwnedArray<EffectCard> cards;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Mixer)
};
}
