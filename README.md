# Solfa Studio

**Chaque note à sa juste place.**

Solfa Studio est un éditeur de justesse note par note, dans l'esprit des grands correcteurs vocaux : il analyse une prise de voix (ou d'un instrument seul), affiche chaque note sous forme de « blob » sur un piano-roll, et te laisse les déplacer, les rendre justes ou les transposer — en gardant le timbre naturel de la voix.

Il fonctionne **en logiciel autonome** et **en plugin VST3** (et AU sur Mac) dans ton DAW : REAPER, Cubase, Ableton Live, FL Studio, Logic…

![Solfa Studio](docs/capture-v0.1.png)

> Version 0.1 — première version de travail. Le code est testé automatiquement à chaque modification (voir l'onglet *Actions*).

## Ce que fait la version 0.9.1

- **Quatre modes de travail** (nouveau en 0.7), en haut de la fenêtre ou avec les touches **1 à 4** :
  - **Éditeur** (orange) : justesse et expression de la voix ;
  - **Chœur** (violet) : le chœur passe au premier plan, ses notes se glissent et se verrouillent ; la voix est atténuée et ne bouge pas par accident ;
  - **Audio → MIDI** (cyan) : les notes MIDI de ta prise, prêtes à glisser sur une piste d'instrument (réglages « alléger » et sources guitare / basse : prochain chantier) ;
  - **Réglages** : tonalité, export, dossier de Solfa, gestes et raccourcis.

  Chaque mode a sa couleur (pastille, boutons, curseurs, barre d'état) et sa carte « Envoyer vers le DAW ». Le mode choisi est enregistré avec le projet.
- **Corrigé en 0.9.1 : curseur de lecture en retard.** Pendant la lecture, Solfa ne redessine plus que la bande du curseur (0,3 à 0,8 ms au lieu de 80 à 130 ms sur un morceau de 2 min 40 en plein écran), le curseur est calé sur l'instant exact où chaque bloc de son part vers la carte son, et le dessin complet est 4 à 6 fois plus rapide (courbe de la voix en cache). Si ta carte son ou un casque Bluetooth ajoute du retard, règle **Réglages → Curseur de lecture**.
- **Nouveau en 0.9** :
  - **Sélection par rectangle** : clic-glisser dans le vide sélectionne plusieurs notes, dans les trois modes (Maj pour ajouter). En mode Chœur, les notes choisies se déplacent ensemble (une seule annulation) et Suppr les libère. Pour déplacer la vue : **Alt + glisser**, le bouton du milieu, ou la molette ;
  - **Écouter le MIDI** (mode Audio → MIDI) : un petit synthé intégré joue tes notes MIDI pendant la lecture, au choix **Piano, Basse** (une octave plus bas), **Violon** ou **Synthé**, en **notes courtes** (0,15 s, pour entendre le rythme) ou **longues**, avec ou sans la voix, et avec son volume. Synthèse calculée sur ton ordinateur, sans aucun fichier de sons à installer.
- **Nouveau en 0.8** :
  - **Tonalité plus fiable** : les notes longues et la note de fin comptent davantage, une gamme qui laisse de côté des notes tenues est écartée. Quand Solfa hésite, il l'écrit (« incertaine ») et propose les deux autres tonalités probables tout en haut du menu ;
  - **Une couleur par voix du chœur** (tierce ↑ violet, quinte ↑ rose, tierce ↓ menthe, octave ↑ or), la même dans le panneau et sur le piano-roll ;
  - **Outils MIDI** : *Déplacer* (V : hauteur et temps, bord droit pour allonger, Maj + clic pour plusieurs notes), *Couper* (C), *Effacer* (E, ou Suppr), *Créer* (D : glisser dans le vide). Tout s'annule, est sauvegardé avec le projet et part dans la carte « Notes MIDI ». *Recalculer depuis la voix* oublie les retouches ;
  - **Raccourcis modifiables** (Réglages → Raccourcis clavier), enregistrés pour toi dans tous tes projets ; sur clavier AZERTY, les touches 1 à 4 marchent avec ou sans Maj ;
  - **Plein écran** (bouton en haut à droite ou F11, Échap pour sortir) : vrai plein écran dans le logiciel autonome ; dans un DAW, Solfa s'agrandit à la taille de l'écran.
- Ouverture d'un fichier **WAV, AIFF, FLAC, OGG ou MP3** (bouton ou glisser-déposer)
- **Analyse automatique** des notes (voix ou instrument monophonique)
- **Piano-roll** avec noms de notes en français (Do3 = do du milieu du piano), courbe de la voix et vibrato visibles
- **Glisser une note** : elle s'aimante au demi-ton ; **Alt + glisser** : réglage fin au cent près
- **Tonalité automatique** : Solfa devine la gamme du morceau (ex. « Sol majeur ») et corrige vers les notes de la gamme ; tu peux aussi la choisir ou rester en chromatique
- **Double-clic** : rend la note juste · **Corriger toute la piste** avec une force réglable (0–100 %)
- **Garder la dérive naturelle** (0–100 %) : à 100 % la voix garde ses petites variations, plus bas la hauteur est lissée sur le centre de chaque note
- Écoute **Avant / Après** (touche A) : les notes reviennent visuellement à leur place d'origine
- **Clic sur une note** : tu l'entends, et en la glissant tu entends le son se transposer en direct
- **Piano de référence** : clic sur le clavier à gauche pour entendre la note juste
- **Zone de travail** : glisser sur la règle du temps pour sélectionner un passage (lecture en boucle dedans), double-clic dessus ou touche Z pour zoomer
- Lecture en boucle, annuler / rétablir (Ctrl+Z / Ctrl+Y)
- **Export** WAV 24 bits, AIFF, FLAC ou OGG
- **Expression** (onglet *Expression*) : pour les notes sélectionnées, **vibrato** de 0 % (effacé) à 200 % (accentué), et **transition** de franche (attaque nette) à glissée (portamento depuis la note précédente). La courbe cyan montre le résultat en direct
- **Découpage des notes plus fiable** (nouveau en 0.4) : les notes sont trouvées par un modèle de Markov caché décodé par Viterbi, sur le principe de pYIN / Tony (Queen Mary University of London), réécrit pour Solfa. Un vibrato large, une attaque prise par en dessous, une chute en fin de note ou une hauteur perdue un instant dans le souffle ne coupent plus la note en morceaux ; les notes répétées, les trilles et les ornements restent séparés
- **Couper une note en plusieurs** (nouveau en 0.5) : en fin de mot, la voix monte ou descend souvent. Clic droit sur la note → *Couper la note ici*, ou touche **C** avec la souris à l'endroit voulu. Chaque morceau se retouche à part (hauteur, vibrato, transition). Clic droit → *Recoller avec la note suivante / précédente* pour revenir en arrière (refusé à travers un silence). Le découpage est sauvegardé avec le projet et s'annule avec Ctrl+Z
- **Générateur de chœurs** (onglet *Chœur*) : tierce ↑, quinte ↑, tierce ↓, octave ↑, empilables pour un accord complet. Trois **styles** (nouveau en 0.3) :
  - *Pop* et *Choral* **composent** une vraie partie pour chaque voix au lieu de copier la mélodie : Solfa déduit les accords portés par la mélodie, puis choisit la ligne de chaque voix sur toute la phrase (notes de l'accord, notes tenues, mouvements contraires, petits intervalles, pas de quintes parallèles, pas de croisement, tessiture respectée). *Choral* suit des règles de conduite des voix plus strictes ;
  - *Classique* garde l'ancien comportement (chaque note transposée dans la gamme). Les projets créés avant la 0.3 s'ouvrent dans ce style, leur son ne change pas.

  **Essayer d'autres notes dans le chœur** (nouveau en 0.6) : attrape une note violette et glisse-la, tu l'entends au piano pendant le geste. Au lâcher, elle est **verrouillée** (petit cadenas) et Solfa **recompose le reste du chœur autour** : les notes voisines la rejoignent en douceur, les autres voix s'écartent pour ne pas la croiser. Double-clic sur une note violette pour la libérer, clic droit pour libérer toute une voix ou tout le chœur. Ctrl+Z annule, et les verrous sont sauvegardés avec le projet.

  Chaque voix a son timbre, un petit retard, son **volume** et sa **place gauche/droite**, et n'apparaît que pendant les notes (pas de respirations doublées). Les voix s'affichent en violet dans le piano-roll
- **Glisser vers le DAW** : trois cartes — *Voix corrigée*, *Notes MIDI* et *Chœur*, à attraper à la souris. Lâche-les dans ton DAW : une nouvelle piste est créée. Le fichier démarre au tout début du projet (avec du silence avant la zone choisie) : dépose-le au début de la timeline, il tombe pile en face de l'original. Les fichiers sont rangés dans `Documents/Solfa Studio/Exports`
- Dans un DAW : **capture de la piste** — insère Solfa en premier effet de ta piste, lance la lecture du passage, arrête : Solfa analyse aussitôt. Ensuite, la version corrigée est jouée à sa place sur la timeline, et les corrections sont **sauvegardées avec le projet** (l'audio capturé est rangé dans `Documents/Solfa Studio/Captures`)
- **Extension ARA2** (nouveau en 0.2) : dans un DAW compatible ARA (REAPER, Cubase, Studio One, Logic…), Solfa lit **directement l'objet audio** de ta piste, sans capture. Les notes apparaissent tout de suite, et la version corrigée est jouée à la place de l'objet, même si tu le déplaces sur la timeline. Si le DAW ne gère pas ARA, la capture reste disponible
- Interface animée en douceur : zoom, défilement, déplacement des notes, sélection, tête de lecture fluide

Le changement de hauteur conserve les formants (le timbre) et ne recalcule que les zones modifiées : le reste de l'audio reste **intact, bit pour bit**.

### Limites connues (honnêtement)

- Une seule voix à la fois (monophonique). Les accords ne sont pas séparés.
- En ARA, Solfa travaille sur **un seul objet audio par piste** (le premier qu'il reçoit). Pour une autre prise, mets-la sur sa propre piste avec son propre Solfa.
- En ARA, Solfa ne gère pas encore l'étirement du temps (time-stretch) fait par le DAW sur l'objet.
- Un seul plugin ARA par piste : si ta piste contient Melodyne, retire-le pour utiliser Solfa en ARA. Dans REAPER, un plugin ARA doit être le **premier effet** de la piste.
- Sans ARA (DAW non compatible), il faut « capturer » le passage en le lisant une fois (comme le mode Transfert de Melodyne).
- Pas d'export MP3 (l'import MP3 fonctionne).
- Les installateurs ne sont pas signés : Windows et macOS afficheront un avertissement au premier lancement.

## Raccourcis

| Geste | Action |
|---|---|
| Glisser une note | La déplacer, au demi-ton près |
| Alt + glisser | Réglage fin, au cent près |
| Double-clic sur une note | La rendre juste |
| ↑ / ↓ | ±1 demi-ton (Alt : ±10 cents) |
| Suppr | Remettre la note d'origine |
| Espace | Lecture / pause |
| Ctrl + molette | Zoom horizontal · Alt + molette : zoom vertical |
| Clic sur la règle | Déplacer la lecture |
| F | Tout afficher |

## Installer

Télécharge l'installateur dans l'onglet **Releases** (ou dans le dernier passage réussi de l'onglet *Actions*) :

- **Windows** : `SolfaStudio-…-Windows-Setup.exe` — installe le logiciel et le plugin VST3 dans `C:\Program Files\Common Files\VST3`. Si Windows affiche « Windows a protégé votre ordinateur », clique sur *Informations complémentaires* puis *Exécuter quand même*.
- **macOS** : `SolfaStudio-…-macOS.pkg` — installe le logiciel, le VST3 et l'AU. Si macOS bloque l'ouverture : clic droit sur le fichier → *Ouvrir*.

Ensuite, dans REAPER : *Options → Preferences → Plug-ins → VST → Re-scan*, puis ajoute **Solfa Studio (VST3)** en **premier effet** de ta piste. REAPER le branche automatiquement en ARA : en bas à droite de Solfa, tu vois **PLUGIN · ARA**.

## Compiler soi-même

Il faut CMake 3.24+ et un compilateur C++17 (Visual Studio 2022, Xcode ou GCC/Clang).

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
./build/solfa_tests   # tests du moteur audio
```

Les dépendances (JUCE 8, Signalsmith Stretch, ARA SDK 2.2.0) sont téléchargées automatiquement, à des versions épinglées. Pour compiler sans ARA : `-DSOLFA_ARA=OFF`.

## Sécurité

- Aucune connexion internet, aucune télémétrie, aucune collecte de données.
- Les fichiers ouverts sont vérifiés avant lecture (format, taille ≤ 2 Go, durée ≤ 30 min) et les données sauvegardées dans un projet sont validées au rechargement.
- Le logiciel autonome n'ouvre pas le micro.

## Licence

Code de Solfa Studio : [GNU AGPL v3](LICENSE). Composants tiers : voir [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
