#include "Prefs.h"

namespace ht
{
Prefs::Prefs()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "settings";
    o.filenameSuffix = ".xml";
    o.folderName = "HypertranceSynth";
    o.osxLibrarySubFolder = "Application Support";
    file = std::make_unique<juce::PropertiesFile> (o);
    items = { { "draft1", 0, &draft1 }, { "draft2", 0, &draft2 }, { "unisonLimit", 16, &unisonLimit }, { "voiceLimit", 32, &voiceLimit }, { "tail", 0, &tail }, { "fxOver", 3, &fxOver },
              { "coreDouble", 1, &coreDouble }, { "exportBest", 0, &exportBest }, { "embed", 0, &embed }, { "modView", 0, &modView }, { "transportStop", 0, &transportStop },
              { "channel", 0, &channel }, { "velocity", 1, &velocity }, { "pedal", 1, &pedal }, { "wheelVibrato", 0, &wheelVibrato }, { "mpe", 0, &mpe }, { "mpeBend", 48, &mpeBend },
              { "tooltips", 1, &tooltips }, { "tooltipDelay", 1, &tooltipDelay }, { "readouts", 0, &readouts }, { "doubleClick", 0, &doubleClick }, { "wheel", 1, &wheel }, { "dragSpeed", 1, &dragSpeed },
              { "confirmLoad", 0, &confirmLoad }, { "waveView", 0, &waveView }, { "waveDetail", 1, &waveDetail }, { "animation", 0, &animation }, { "coreFrames", 2, &coreFrames }, { "startTab", 0, &startTab },
              { "showFooter", 1, &showFooter }, { "rememberSize", 1, &rememberSize }, { "typeOctave", 6, &typeOctave }, { "keyVelocity", 0, &keyVelocity }, { "seqHear", 1, &seqHear }, { "bendLock", 0, &bendLock } };
    reload();
}
int Prefs::get (const char* key) const { for (const auto& i : items) if (std::strcmp (i.key, key) == 0) return i.value->load(); jassertfalse; return 0; }
void Prefs::set (const char* key, int v)
{
    for (const auto& i : items) if (std::strcmp (i.key, key) == 0) i.value->store (v);
    file->setValue (key, v); file->saveIfNeeded(); ++changes;
}
void Prefs::resetAll() { for (const auto& i : items) { i.value->store (i.def); file->removeValue (i.key); } file->saveIfNeeded(); ++changes; }
void Prefs::reload() { for (const auto& i : items) i.value->store (file->getIntValue (i.key, i.def)); ++changes; }
} // namespace ht
