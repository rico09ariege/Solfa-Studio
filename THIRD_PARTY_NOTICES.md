# Composants tiers

| Composant | Rôle | Licence |
|---|---|---|
| [JUCE 8](https://juce.com) | Interface, audio, formats de plugin | Licence JUCE 8 (« Starter », gratuite) ou AGPLv3 |
| [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) 1.4.0 | Changement de hauteur avec conservation des formants | MIT |
| [Signalsmith Linear](https://github.com/Signalsmith-Audio/linear) 0.6.6 | FFT pour Signalsmith Stretch | MIT |
| [VST 3 SDK](https://github.com/steinbergmedia/vst3sdk) (via JUCE) | Format de plugin VST3 | MIT (depuis la version 3.8) |
| [ARA SDK](https://github.com/Celemony/ARA_SDK) 2.2.0 (ARA_API, ARA_Library) | Extension ARA2 (lecture directe des objets du DAW) | Apache 2.0 — © Celemony Software GmbH |
| [Space Grotesk](https://github.com/floriankarsten/space-grotesk) | Police de l'interface | SIL Open Font License 1.1 (`Resources/Fonts/OFL-SpaceGrotesk.txt`) |
| [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) | Police des chiffres | SIL Open Font License 1.1 (`Resources/Fonts/OFL-JetBrainsMono.txt`) |

VST est une marque déposée de Steinberg Media Technologies GmbH.
ARA Audio Random Access est une technologie de Celemony Software GmbH ; Solfa Studio n'est ni affilié à Celemony ni approuvé par Celemony.

Avis du SDK ARA (fichier NOTICE, licence Apache 2.0) : « This module bundles the ARA API, ARA Library and ARA Examples by Celemony Software GmbH as ARA Audio Random Access SDK, available under the Apache License 2.0. » Solfa Studio n'utilise que ARA_API et ARA_Library, sans modification.
