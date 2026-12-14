// Solfa Studio — raccourcis clavier modifiables
// Enregistrés pour l'utilisateur (pas dans le projet) : Documents de l'application / Solfa Studio.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>
#include <array>

namespace solfa
{

enum class Action
{
    modeEditor, modeChoir, modeMidi, modeSettings,
    play, beforeAfter, fitAll, zoomRange, cutNote,
    undo, redo, selectAll, openFile, exportAudio,
    midiMove, midiErase, midiDraw,
    fullscreen, help,
    count
};

struct ActionInfo
{
    const char* id;       // identifiant stable (fichier de réglages)
    const char* label;    // UTF-8, affiché
    const char* group;    // UTF-8
};

class Shortcuts
{
public:
    static constexpr int numActions = (int) Action::count;

    /** `settingsFile` : fichier de réglages à utiliser (vide = emplacement par défaut de l'utilisateur). */
    explicit Shortcuts (const juce::File& settingsFile = {});

    static const ActionInfo& info (Action a);
    static juce::KeyPress defaultKey (Action a);

    juce::KeyPress get (Action a) const { return keys[(size_t) a]; }
    /** Attribue une touche ; si une autre action l'avait, elle la perd. Renvoie cette action (ou count). */
    Action set (Action a, const juce::KeyPress& k);
    void clear (Action a) { keys[(size_t) a] = {}; save(); }
    void resetAll();

    /** L'action liée à cette touche (Ctrl et Cmd sont équivalents, lettres sans casse). */
    bool find (const juce::KeyPress& k, Action& out) const;
    static bool same (const juce::KeyPress& a, const juce::KeyPress& b);
    /** Touche réservée (flèches, Suppr, Échap…) : non attribuable. */
    static bool isReserved (const juce::KeyPress& k);
    /** Nom de la touche en français (« Ctrl + Z », « Espace »…). */
    static juce::String describe (const juce::KeyPress& k);

    void save();

    /** Autres préférences de l'utilisateur rangées dans le même fichier (valeurs bornées par l'appelant). */
    double getPref (const juce::String& name, double def) const;
    void setPref (const juce::String& name, double value);

private:
    void load();
    std::array<juce::KeyPress, numActions> keys;
    std::unique_ptr<juce::PropertiesFile> props;
};

} // namespace solfa
