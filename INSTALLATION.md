# FORCE MULTI COMPRESSOR — v0.2.7 / MK I 3.0
Liberty Music Software — version candidate de distribution.

## Installation macOS Apple Silicon
1. Décompresser l'archive GitHub Actions, puis le ZIP du format choisi.
2. Fermer le DAW avant de remplacer une ancienne version.
3. Copier le bundle entier, sans modifier son contenu :
   - VST3 : ~/Library/Audio/Plug-Ins/VST3/
   - Audio Unit : ~/Library/Audio/Plug-Ins/Components/
4. Relancer le DAW et demander une nouvelle analyse des plug-ins.
Cette version ARM64 est signée ad hoc et n'est pas notariée. Gatekeeper peut la bloquer. La signature Developer ID et la notarisation restent des étapes de commercialisation.

## Installation Windows x64
Décompresser les deux niveaux d'archives, fermer le DAW et copier le dossier entier Force Multi Compressor.vst3 dans C:\Program Files\Common Files\VST3. Relancer le DAW et actualiser les plug-ins.

## Vérification de l'intégrité
Dans le dossier contenant le ZIP et le fichier .sha256, vérifier le ZIP avant extraction :
macOS : shasum -a 256 -c NOM_DU_ZIP.sha256
Windows PowerShell : Get-FileHash -Algorithm SHA256 -LiteralPath 'NOM_DU_ZIP'
Comparer le résultat Windows à la valeur du fichier .sha256.

## Qualification physique avant approbation
- Scanner VST3 et AU dans les DAW disponibles.
- Vérifier l'interface, le navigateur de presets, les menus et le redimensionnement.
- Vérifier le traitement mono/stéréo, l'automation, le rappel de session et le bypass.
- Écouter les transitions et contrôler la stabilité sur une session réelle.
- Consigner le DAW, sa version, le système, le format, la fréquence, le buffer et les anomalies.
Les résultats CI ne constituent pas une certification matérielle ou une approbation commerciale.
