// Solfa Studio — raccourcis clavier modifiables
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Shortcuts.h"

#include <cmath>

namespace solfa
{

static const ActionInfo kInfo[Shortcuts::numActions] = {
    { "modeEditor",   "Mode Éditeur",                    "Modes" },
    { "modeChoir",    "Mode Chœur",                      "Modes" },
    { "modeMidi",     "Mode Audio → MIDI",               "Modes" },
    { "modeSettings", "Réglages",                        "Modes" },
    { "play",         "Lecture / pause",                 "Écoute" },
    { "beforeAfter",  "Avant / après",                   "Écoute" },
    { "fitAll",       "Tout afficher",                   "Vue" },
    { "zoomRange",    "Zoom sur la zone",                "Vue" },
    { "cutNote",      "Couper la note (outil Couper en MIDI)", "Édition" },
    { "undo",         "Annuler",                         "Édition" },
    { "redo",         "Rétablir",                        "Édition" },
    { "selectAll",    "Tout sélectionner",               "Édition" },
    { "openFile",     "Ouvrir un fichier",               "Fichier" },
    { "exportAudio",  "Exporter la voix corrigée",       "Fichier" },
    { "midiMove",     "MIDI : outil Déplacer",           "Audio → MIDI" },
    { "midiErase",    "MIDI : outil Effacer",            "Audio → MIDI" },
    { "midiDraw",     "MIDI : outil Créer",              "Audio → MIDI" },
    { "fullscreen",   "Plein écran",                     "Vue" },
    { "help",         "Gestes et raccourcis",            "Aide" },
};

const ActionInfo& Shortcuts::info (Action a) { return kInfo[juce::jlimit (0, numActions - 1, (int) a)]; }

juce::KeyPress Shortcuts::defaultKey (Action a)
{
    const auto cmd = juce::ModifierKeys::commandModifier;
    switch (a)
    {
        case Action::modeEditor:   return juce::KeyPress ('1');
        case Action::modeChoir:    return juce::KeyPress ('2');
        case Action::modeMidi:     return juce::KeyPress ('3');
        case Action::modeSettings: return juce::KeyPress ('4');
        case Action::play:         return juce::KeyPress (juce::KeyPress::spaceKey);
        case Action::beforeAfter:  return juce::KeyPress ('A');
        case Action::fitAll:       return juce::KeyPress ('F');
        case Action::zoomRange:    return juce::KeyPress ('Z');
        case Action::cutNote:      return juce::KeyPress ('C');
        case Action::undo:         return juce::KeyPress ('Z', cmd, 0);
        case Action::redo:         return juce::KeyPress ('Y', cmd, 0);
        case Action::selectAll:    return juce::KeyPress ('A', cmd, 0);
        case Action::openFile:     return juce::KeyPress ('O', cmd, 0);
        case Action::exportAudio:  return juce::KeyPress ('E', cmd, 0);
        case Action::midiMove:     return juce::KeyPress ('V');
        case Action::midiErase:    return juce::KeyPress ('E');
        case Action::midiDraw:     return juce::KeyPress ('D');
        case Action::fullscreen:   return juce::KeyPress (juce::KeyPress::F11Key);
        case Action::help:         return juce::KeyPress ('H');
        case Action::count:        break;
    }
    return {};
}

Shortcuts::Shortcuts (const juce::File& settingsFile)
{
    for (int i = 0; i < numActions; ++i) keys[(size_t) i] = defaultKey ((Action) i);
    juce::PropertiesFile::Options o;
    o.applicationName = "Solfa Studio";
    o.filenameSuffix = ".settings";
    o.folderName = "Solfa Studio";
    o.osxLibrarySubFolder = "Application Support";
    o.storageFormat = juce::PropertiesFile::storeAsXML;
    o.millisecondsBeforeSaving = 0;
    props = std::make_unique<juce::PropertiesFile> (settingsFile == juce::File() ? o.getDefaultFile() : settingsFile, o);
    load();
}

// Ctrl et Cmd équivalents (comme ailleurs dans Solfa), lettres sans casse, boutons de souris ignorés
static int normFlags (const juce::ModifierKeys& m)
{
    int f = 0;
    if (m.isCtrlDown() || m.isCommandDown()) f |= 1;
    if (m.isShiftDown()) f |= 2;
    if (m.isAltDown()) f |= 4;
    return f;
}

static int normKey (int code)
{
    if (code >= 'a' && code <= 'z') return code - 'a' + 'A';
    // Clavier AZERTY : la rangée des chiffres sans Maj donne & é " ' ( - è _ ç à
    switch (code)
    {
        case '&': return '1';  case 0xe9: return '2';  case '"': return '3';  case '\'': return '4';
        case '(': return '5';  case '-': return '6';   case 0xe8: return '7'; case '_': return '8';
        case 0xe7: return '9'; case 0xe0: return '0';
        default: return code;
    }
}

bool Shortcuts::same (const juce::KeyPress& a, const juce::KeyPress& b)
{
    if (! a.isValid() || ! b.isValid()) return false;
    const int ka = normKey (a.getKeyCode()), kb = normKey (b.getKeyCode());
    if (ka != kb) return false;
    int fa = normFlags (a.getModifiers()), fb = normFlags (b.getModifiers());
    if (ka >= '0' && ka <= '9') { fa &= ~2; fb &= ~2; } // chiffres : avec ou sans Maj (AZERTY / QWERTY)
    return fa == fb;
}

bool Shortcuts::isReserved (const juce::KeyPress& k)
{
    const int c = k.getKeyCode();
    return c == juce::KeyPress::escapeKey || c == juce::KeyPress::upKey || c == juce::KeyPress::downKey
        || c == juce::KeyPress::leftKey || c == juce::KeyPress::rightKey || c == juce::KeyPress::deleteKey
        || c == juce::KeyPress::backspaceKey || c == juce::KeyPress::homeKey || c == juce::KeyPress::tabKey
        || c == juce::KeyPress::returnKey;
}

bool Shortcuts::find (const juce::KeyPress& k, Action& out) const
{
    for (int i = 0; i < numActions; ++i)
        if (same (keys[(size_t) i], k)) { out = (Action) i; return true; }
    return false;
}

Action Shortcuts::set (Action a, const juce::KeyPress& k)
{
    if ((int) a < 0 || (int) a >= numActions || ! k.isValid() || isReserved (k)) return Action::count;
    Action lost = Action::count;
    for (int i = 0; i < numActions; ++i)
        if (i != (int) a && same (keys[(size_t) i], k)) { keys[(size_t) i] = {}; lost = (Action) i; }
    keys[(size_t) a] = k;
    save();
    return lost;
}

void Shortcuts::resetAll()
{
    for (int i = 0; i < numActions; ++i) keys[(size_t) i] = defaultKey ((Action) i);
    save();
}

void Shortcuts::load()
{
    if (props == nullptr) return;
    for (int i = 0; i < numActions; ++i)
    {
        const auto name = juce::String ("key.") + kInfo[i].id;
        if (! props->containsKey (name)) continue;
        const auto desc = props->getValue (name).substring (0, 64); // valeur bornée : fichier modifiable à la main
        if (desc == "none") { keys[(size_t) i] = {}; continue; }
        const auto k = juce::KeyPress::createFromDescription (desc);
        if (k.isValid() && ! isReserved (k)) keys[(size_t) i] = k;
    }
    // Deux actions sur la même touche (fichier modifié à la main) : la seconde la perd
    for (int i = 0; i < numActions; ++i)
        for (int j = i + 1; j < numActions; ++j)
            if (same (keys[(size_t) i], keys[(size_t) j])) keys[(size_t) j] = {};
}

double Shortcuts::getPref (const juce::String& name, double def) const
{
    if (props == nullptr || ! props->containsKey ("pref." + name)) return def;
    const double v = props->getValue ("pref." + name).substring (0, 32).getDoubleValue();
    return std::isfinite (v) ? v : def;
}

void Shortcuts::setPref (const juce::String& name, double value)
{
    if (props == nullptr || ! std::isfinite (value)) return;
    props->setValue ("pref." + name, value);
    props->saveIfNeeded();
}

void Shortcuts::save()
{
    if (props == nullptr) return;
    for (int i = 0; i < numActions; ++i)
        props->setValue (juce::String ("key.") + kInfo[i].id,
                         keys[(size_t) i].isValid() ? keys[(size_t) i].getTextDescription() : juce::String ("none"));
    props->saveIfNeeded();
}

juce::String Shortcuts::describe (const juce::KeyPress& k)
{
    if (! k.isValid()) return juce::String::fromUTF8 ("—");
    juce::StringArray parts;
    const auto m = k.getModifiers();
   #if JUCE_MAC
    if (m.isCommandDown()) parts.add ("Cmd");
    if (m.isCtrlDown() && ! m.isCommandDown()) parts.add ("Ctrl");
   #else
    if (m.isCtrlDown() || m.isCommandDown()) parts.add ("Ctrl");
   #endif
    if (m.isAltDown()) parts.add ("Alt");
    if (m.isShiftDown()) parts.add ("Maj");
    const int c = k.getKeyCode();
    juce::String key;
    if (c == juce::KeyPress::spaceKey) key = "Espace";
    else if (c >= juce::KeyPress::F1Key && c <= juce::KeyPress::F12Key) key = "F" + juce::String (c - juce::KeyPress::F1Key + 1);
    else if (c == juce::KeyPress::pageUpKey) key = juce::String::fromUTF8 ("Page préc.");
    else if (c == juce::KeyPress::pageDownKey) key = "Page suiv.";
    else if (c == juce::KeyPress::endKey) key = "Fin";
    else if (c == juce::KeyPress::insertKey) key = juce::String::fromUTF8 ("Inser");
    else if (c > 32 && c < 127) key = juce::String::charToString ((juce::juce_wchar) normKey (c));
    else key = k.getTextDescription().fromLastOccurrenceOf ("+ ", false, false);
    parts.add (key);
    return parts.joinIntoString (" + ");
}

} // namespace solfa
