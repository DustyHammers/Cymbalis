#include "CymbalisPageModel.h"

CymbalisPageModel::CymbalisPageModel (CymbalisProcessor& p, const juce::Component& popupLayer, ShowPopup showPopupIn,
                                      std::function<void()> closePopupIn)
    : processor (p), layer (popupLayer), show (std::move (showPopupIn)), close (std::move (closePopupIn))
{
}

juce::RangedAudioParameter& CymbalisPageModel::knobParameter (KnobId knob)
{
    const char* id = CymbalisProcessor::paramVelocitySensitivity;
    switch (knob)
    {
        case KnobId::velocitySensitivity: id = CymbalisProcessor::paramVelocitySensitivity; break;
        case KnobId::volume:              id = CymbalisProcessor::paramVolumeDb; break;
        case KnobId::pan:                 id = CymbalisProcessor::paramPan; break;
        case KnobId::blendPosition1:      id = CymbalisProcessor::paramBlend1; break;
        case KnobId::blendPosition2:      id = CymbalisProcessor::paramBlend2; break;
    }
    auto* parameter = processor.parameters().getParameter (id);
    jassert (parameter != nullptr); // the five parameters always exist (docs/UI_SPEC.md section 9)
    return *parameter;
}

void CymbalisPageModel::showPopup (std::unique_ptr<juce::Component> popup, const juce::Component& from, juce::Rectangle<int> bounds,
                                   std::function<void()> onClose)
{
    show (std::move (popup), layer.getLocalArea (&from, bounds), std::move (onClose));
}

void CymbalisPageModel::closePopup()
{
    close();
}
