<p align="center">
  <img src="assets/logo.png" alt="JAAJ Clicker" width="275">
</p>

<p align="center"><a href="README.md">English</a> · <b>Français</b></p>

<p align="center"><a href="https://github.com/wheezaa/JAAJ-Clicker/releases/latest"><b>Télécharger la dernière version</b></a></p>

# JAAJ Clicker

Un autoclicker pour le PvP en Minecraft 1.7.10 et 1.8.9, sur Windows, Linux et macOS. Tu maintiens le bouton de la souris, il clique au CPS que tu as choisi. Il supprime aussi le hit delay et clique à 20 CPS pile quand ta cible peut reprendre des dégâts.

Un seul programme, rien à installer, aucun mod, n'importe quel launcher.

<p align="center">
  <img src="assets/screenshots/clicker-fr.png" alt="Les cartes Clic gauche et Clic droit, chacune avec sa plage de CPS, au-dessus des quatre slots de combat : Hit reset, W-tap, Jump reset et Spikes" width="560">
</p>

## Démarrer

1. Lance Minecraft.
2. Lance JAAJ Clicker :
   - Windows : `JAAJ-Clicker.exe`.
   - Linux : `jaaj-clicker`, après un `chmod +x jaaj-clicker` la première fois.
   - macOS : dézippe `JAAJ-Clicker-macOS.zip`, puis ouvre `JAAJ Clicker.app`. La première fois, autorise-le dans Réglages Système, Confidentialité et sécurité, sous Accessibilité et Surveillance de l'entrée, puis rouvre-le. La version macOS est une bêta : personne ne l'a encore essayée sur un vrai Mac, alors dis-nous comment ça se passe.
3. Maintiens le clic gauche ou droit en jeu.

Tes réglages s'enregistrent dans `config.ini` : dans `%APPDATA%\JAAJ Clicker\` sur Windows (Paramètres, Ouvrir le dossier t'y emmène), dans `~/.config/jaaj-clicker/` sur Linux, dans `~/Library/Application Support/JAAJ Clicker/` sur macOS.

## Les clics

Chaque bouton de la souris a sa plage de CPS, avec une décimale (20,5 marche). Chaque clic tire un CPS au hasard dans la plage, et deux clics ne sont jamais plus espacés que ton CPS min ne le permet : le min est un vrai plancher, tu ne laisses jamais de trou.

Le No Hit Delay est toujours actif : en 1.8, un clic raté bloque le suivant pendant une demi-seconde, et le clicker annule cette attente.

Pour taper une valeur exacte, clique sur les gros chiffres au-dessus de la barre.

## Le combat

Ces quatre options sont dans les slots en bas de la page Clicker et ont besoin de la connexion au jeu. Survole un slot pour voir ce qu'il fait, clique dessus pour l'allumer ou l'éteindre. Le Hit reset est actif dès le départ, tu actives les autres quand tu veux.

En 1.8, un joueur que tu touches ne peut plus prendre de dégâts pendant 10 ticks, soit 500 ms. Le Hit reset clique à 20 CPS ou plus pile quand ce temps se termine et jusqu'à ton hit suivant, pour que tu tapes en premier. Il fait pareil un instant quand tu prends un hit en visant un joueur : en sprint, chaque clic qui l'atteint réduit le KB que tu viens de prendre. Il peut dépasser ta plage de CPS, jusqu'à ta Limite de CPS. Il vise avec ta latence, mesurée sur tes propres hits : rien à régler.

Certains serveurs limitent les CPS. Règle la Limite de CPS sous Plus de réglages, dans la carte du clic gauche, et rien sur le clic gauche ne la dépasse, Hit reset et Spikes compris.

Le W-tap relance ton sprint après chaque hit. Le serveur ne compte le KB de ton sprint qu'une fois, donc un deuxième hit dans la même course pousse moins. Le clicker relâche avancer jusqu'à ce que ton sprint soit coupé, te rend la touche dès que le joueur est assez loin, et relance le sprint pour toi. Garde juste avancer maintenu.

Le Jump reset saute au tick où tu prends un hit, quand tu sprintes vers le joueur que tu vises. Le saut te pousse vers lui : tu prends moins de KB et tu restes près.

Les Spikes sont de courtes rafales au-dessus de ta plage de CPS. Tu choisis combien de CPS elles ajoutent à ton max : à 12 CPS, +5–7 donne des rafales de 17 à 19. Une rafale part quand ton viseur arrive sur un joueur, puis toutes les 1 à 3 secondes tant que tu restes dessus.

## Objets et menus

Le clicker lit ce que tu tiens en main et l'écran ouvert, grâce à une petite bibliothèque qu'il charge dans le jeu.

Choisis des objets sur une colonne et elle ne clique qu'avec l'un d'eux en main : épées, haches ou main vide à gauche, blocs, canne à pêche ou projectiles à droite. Avec une canne à pêche, le clic droit tourne à 4 CPS : un lancer et un retour toutes les 500 ms. Le clic droit ne part jamais avec un arc, de la nourriture, une potion, un seau ou une ender pearl en main, donc rien n'est gaspillé.

Avec Break blocks (actif dès le départ), viser un bloc maintient le clic, donc tu mines normalement. Avec Inventaire, garde Shift et le clic gauche dans un inventaire ou un coffre pour déplacer les objets aux mêmes CPS. Sans Shift, un clic y reste un clic normal. Dans le chat et le menu pause, le clicker s'arrête toujours. Le Jitter ajoute de petits mouvements de visée aléatoires pendant les clics. Ces trois-là sont sous Plus de réglages, dans la carte du clic gauche, avec les objets du clic gauche et la Limite de CPS.

## Arène et profils

<p align="center">
  <img src="assets/screenshots/arena-fr.png" alt="La page Arène : une barre par clic et un cœur par hit, à côté des stats de combat" width="560">
</p>

Maintiens un bouton sur le test de clic pour voir tes clics contre un joueur simulé : une barre par clic, les rafales en blanc, un cœur par hit. Les Stats de combat comptent tes vrais combats dans Minecraft : hits, temps entre deux hits, meilleur combo et latence.

Un profil garde tous tes réglages de clic sous un nom. Change de profil depuis le menu du haut ou avec une touche. Partager te donne un code, et ton pote le colle dans Importer pour avoir les mêmes réglages. Une touche active ou coupe chaque clic, une autre passe au profil suivant. Tu entends un petit son quand elles agissent, et tu peux couper les Sons dans les Paramètres. L'appli est en français et en anglais.

Tu peux aussi lier un profil à un serveur, sur la page Paramètres : rejoins-le, puis utilise le bouton « Lier à un serveur » du profil. Il s'active tout seul quand tu rejoins ce serveur depuis la liste des serveurs ou la connexion directe. Le lien reste sur ton PC, les codes de partage ne le contiennent pas.

## Questions

**Mon antivirus le signale.**
Le clicker charge une petite bibliothèque dans le jeu, et certains antivirus n'aiment pas ça.

**Ça n'affiche pas « Jeu connecté ».**
Le clicker a besoin de Minecraft 1.7.10 ou 1.8.9 avec Java 64 bits. Lance Minecraft et son launcher normalement, pas en administrateur. Clique sur l'état du lien, en haut à droite, pour voir ce qui manque. Sur Linux, un launcher installé en Flatpak ou en Snap garde le jeu dans un bac à sable que le clicker ne peut pas atteindre.

**Comment je mets à jour ?**
Quand une nouvelle version sort, un bouton « Mise à jour » apparaît en haut. Clique dessus, puis sur Mettre à jour : le clicker télécharge la nouvelle version, la vérifie et redémarre tout seul, et tes réglages restent. Sur Linux et macOS, relance Minecraft ensuite. Si tu es en 3.0.0 ou avant, télécharge la nouvelle version ici une fois à la main.

**Un truc cloche après une mise à jour.**
Relance Minecraft.

**Il ne réagit pas sur Linux.**
Le clicker a besoin d'une session X11, ou de XWayland sous Wayland. Minecraft 1.8.9 passe de toute façon par XWayland.

**macOS refuse de l'ouvrir.**
L'appli n'est pas signée par Apple. Dans Réglages Système, Confidentialité et sécurité, clique sur Ouvrir quand même.

**Où je peux l'utiliser ?**
Sur les serveurs qui autorisent les autoclickers. Vérifie les règles du serveur avant.

<details>
<summary><b>Le compiler toi-même</b></summary>

Sur Windows, il te faut Visual Studio 2022 Build Tools avec le C++ workload.

```powershell
$cmake = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -G "Visual Studio 17 2022" -A x64
& $cmake --build build --config Release
```

Le programme arrive dans `build/Release/JAAJ Clicker.exe`.

Sur Linux, il te faut CMake, un compilateur C++20, SDL3 et les en-têtes X11 (Xi, Xtst, Xfixes). Si SDL3 n'est pas installé, CMake le télécharge et le compile.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Le programme arrive dans `build/jaaj-clicker`.

Sur macOS, il te faut les Xcode Command Line Tools et CMake. CMake télécharge et compile SDL3.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

L'appli arrive dans `build/JAAJ Clicker.app`.

</details>

## Licence

© wheezaa. Tous droits réservés.

Le code et les logos (`assets/`, sauf `assets/fonts/`) sont l'œuvre originale de l'auteur. Ils ne peuvent pas être copiés, modifiés ni partagés sans autorisation.

Le code tiers dans `external/` garde sa propre licence :

- [Dear ImGui](https://github.com/ocornut/imgui) : MIT
- [SDL3](https://github.com/libsdl-org/SDL), utilisé sur Linux et macOS : zlib
- En-têtes JNI d'OpenJDK 8 : GPLv2 avec l'exception Classpath

Les polices [Rubik](https://github.com/googlefonts/rubik) (`OFL-Rubik.txt`) et [Jersey 10](https://github.com/scfried/soft-type-jersey) (`OFL-Jersey10.txt`) dans `assets/fonts/` sont sous SIL Open Font License 1.1.
