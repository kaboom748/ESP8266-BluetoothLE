# WemoLink 7.5 pour ESP32-S3

La carte est le central de test du Wemos. Elle utilise UART0 à 115 200 bit/s, avec une commande ASCII terminée par LF. Attendre `STATUS` avec `board=ESP32S3`, `rev=7.5`, `ready=1`, `scan=0` et `link=0`. Le contrôleur reste au repos jusqu'à une commande. L'adresse du S3 se termine par 06 en mode ordinaire ou 07 en mode DURABLE. Le C5 utilise 02 et 03. Le C6 utilise 04 et 05. Un seul central à la fois doit contacter le Wemos se terminant par 01. Les services sont accessibles sans authentification ni chiffrement. Utiliser uniquement des valeurs publiques de test.

## Connexion rapide et endurance

1. Lancer `QUICK`, `ENDURE 30` ou `ENDURE 1800` sur le central. Envoyer ensuite `PHONE` au Wemos pendant les sept secondes de recherche de connexion. Le mode `PHONE37` sert au diagnostic radio sur le canal d'annonce 37. Après chaque essai attendre `END mode=...` sur le central avant de recommencer. La commande `STOP` interrompt l'essai.
2. `QUICK` utilise le handle 9 connu et écrit avec réponse une valeur de neuf octets. Le central la relit immédiatement. Le bilan attendu est `END mode=QUICK ok=1 verified=1 held=0 established=1`. Ce test ne refait pas la découverte GATT. Distinguer le succès final et le succès dès la première tentative en comptant les lignes `RETRY`.
3. `ENDURE` accepte de 30 à 1 800 secondes, avec 1 800 secondes par défaut. Le S3 recherche le service 82560001 et sa caractéristique 82560002 par UUID avant le premier cycle. Une fois le handle confirmé, la ligne `ENDURE BEGIN` fournit l'horodatage de référence. Les écritures visent les échéances 0, 1 000, 2 000 ms et ainsi de suite. Après la dernière relecture réussie, le central reste connecté jusqu'à la fin de la dernière seconde demandée puis demande une déconnexion.
4. Chaque `CYCLE` contient son index i à partir de 1, l'échéance due, l'instant de départ start, la réception de l'acquittement ack_ms, la réception de la relecture finish et les codes wr et rd. Les durées sont en millisecondes depuis BEGIN. Le champ ms est l'heure de fin sur le compteur local de la carte en millisecondes. Le compteur reboucle modulo 2³².
5. `sent` contient le préfixe Q ou E suivi de quatre chiffres hexadécimaux propres à l'essai et de quatre chiffres hexadécimaux numérotant le cycle. Le champ `read` reproduit les octets lus uniquement quand la longueur et les neuf octets correspondent. Dans les autres cas, le champ indique un tiret. Les lectures validées ont wr=0, rd=0 et equal=1. Le code −1 correspond à une opération non confirmée.
6. Un cycle terminé à l'échéance du cycle suivant ou plus tard reçoit late=1. La série se poursuit sans décaler les échéances, mais ce retard invalide le bilan. Une erreur ATT ou une lecture différente entraîne l'arrêt. Chaque opération est limitée à 4,8 s. ENDURE dispose de 24 s supplémentaires pour l'établissement et les opérations de fermeture, suivies de 5 s avant le redémarrage de secours.
7. Pour `ENDURE 1800`, contrôler 1 800 cycles, écritures acquittées et relectures exactes, puis late=0 et span_ms au moins égal à 1 800 000. Le champ max_lag est le plus grand retard de départ observé. Le compteur retries est le maximum signalé par le contrôleur. Vérifier enfin `END mode=ENDURE ok=1 verified=1 held=1 established=1` ainsi que stopped=0, error=0 et discovered=1.

Ces deux modes utilisent un intervalle de 45 ms à la puissance normale du central. Ils ne modifient pas les réglages d'émission du Wemos. Les durées concernent le contrôleur local et les retours des opérations ATT.

## Comparaison à puissance réduite

Vérifier `weak=1 weak12=1` dans `STATUS`. Attendre la fin de chaque essai avant de lancer le suivant et redémarrer les annonces du Wemos pour chaque connexion.

| Commande d’exemple | Consigne nominale du S3 | Vérification |
| --- | --- | --- |
| `MOBILE REF74` | Réglage existant | Relever `TXPOWER scope=CHECK` pour la référence à puissance inchangée. |
| `WEAK BAS74` | −15 dBm, indice 3 | Contrôler `read_dbm=-15` et `ok=1` pour la connexion. |
| `WEAK12 BAS12` | −12 dBm, indice 4 | Contrôler `read_dbm=-12` et `ok=1` pour la connexion. |

La valeur publique est facultative, avec les mêmes règles que pour `MOBILE`. Chaque mode suit les intervalles 45 → 7,5 → 45 ms et conserve la même vérification GATT sur 12 s. Le récapitulatif de liaison conserve le préfixe `MOBILE SUMMARY`. La ligne `END` indique le nom exact de la commande.

Avant l’appel, le S3 lit et conserve les deux réglages `DEFAULT` et `INIT`. Il écrit chaque consigne et contrôle la valeur relue. Il règle le handle `CONN` dès que NimBLE signale la connexion. Les lignes `TXPOWER scope=CHECK` consignent les lectures sur le handle au début de la liaison, après chaque changement d’intervalle, pendant le maintien et à la dernière relecture GATT. Le premier événement radio peut précéder le réglage explicite de ce handle. Le contrôleur ne fournit aucune mesure étalonnée par paquet.

Pour les essais à puissance réduite, toute erreur de réglage ou incohérence de lecture invalide l’essai. L’indice 255 et la valeur 127 dans les champs en dBm signalent une lecture indisponible. Après déconnexion, le S3 restaure les deux réglages initiaux. Vérifier `TXPOWER SUMMARY target_dbm=-15 checks=… restored=1` et `END mode=WEAK ok=1 verified=1 held=1` pour l’essai à −15 dBm. Si la restauration échoue, la carte se bloque à `ready=0` et doit être redémarrée.

Les valeurs sont les consignes rapportées par le contrôleur. Utiliser la lecture de référence pour calculer leur écart nominal. Le RSSI lu sur le S3 concerne le sens Wemos vers S3. Pour évaluer le sens opposé, il faut une observation côté Wemos ou une capture indépendante dans des conditions inchangées. Le test ne définit aucune équivalence en mètres.

Le SDK local Arduino ESP32 3.3.12 fournit les types et indices dans `tools/esp32c6-libs/3.3.12/include/bt/include/esp32c6/include/esp_bt.h` et les fonctions `esp_ble_tx_power_set_enhanced` et `esp_ble_tx_power_get_enhanced` dans `lib/libbt.a`. La carte utilise un handle nul pour `DEFAULT` et `INIT`, puis le handle NimBLE réel pour `CONN`.

Ce client central NimBLE établit une connexion avec le Wemos de laboratoire. Il utilise l’adresse de test `C2:82:66:BE:EF:06` par défaut et cible uniquement `C2:82:66:BE:EF:01`. Le mode `DURABLE` emploie une deuxième identité de test `C2:82:66:BE:EF:07` sur le même matériel S3. Le contrôleur ne démarre aucune recherche à la mise sous tension.

## Essai sur le banc

Utiliser UART0 à 115 200 bit/s, une commande ASCII par ligne, fin LF. Vérifier `STATUS` et attendre `fw=ACTIVE7 ready=1`, `scan=0` et `link=0`. Démarrer la commande du S3 puis lancer les annonces connectables du Wemos pendant les sept secondes de recherche.

| Commande | Résultat attendu |
| --- | --- |
| `LINK` | Le S3 maintient la liaison six secondes sans requête GATT applicative, puis se déconnecte. Chercher `END mode=LINK ok=1` et `held=1`. |
| `CONNECT` | Le S3 choisit quatre caractères hexadécimaux aléatoires, découvre le service, lit, écrit et relit la caractéristique, puis se déconnecte. |
| `CONNECT AB12` | Même essai avec 1 à 5 caractères ASCII imprimables. Choisir une valeur différente de celle qui est déjà sur le Wemos. |
| `LONG` | Le S3 recherche le service par UUID, lit la caractéristique, écrit 20 caractères hexadécimaux aléatoires puis relit les 20 caractères. |
| `LONG 0123456789ABCDEFGHIJ` | Même essai avec exactement 20 caractères ASCII imprimables. Vérifier la présence de `long_cap=20` dans `STATUS` avant de lancer l’essai. |
| `DURABLE` | Le S3 passe à l’identité de test finissant par 07, repère une annonce connectable, se connecte, effectue le cycle de 20 octets puis attend 25 s avant une deuxième relecture. Il rétablit l’identité finissant par 06 après la déconnexion. |
| `UPDATE` | Après le cycle de 20 octets, le S3 demande de passer de 60 à 45 ms entre événements, contrôle l’intervalle signalé par le contrôleur et relit les données. |
| `UPDATE75` | Même essai avec un intervalle de 75 ms au lieu de 45 ms. |
| `UPDATE15` | Même essai avec un intervalle de 15 ms. Le contrôleur doit signaler la valeur brute 12. |
| `SUBSCRIBE` | Le S3 découvre le descripteur de configuration, s’abonne aux notifications puis aux indications et vérifie une valeur distincte pour chaque mode. Il se désabonne puis ferme la connexion. |
| `MATRIX` | Sur une même liaison, le S3 écrit puis relit toutes les longueurs de 1 à 20 octets. La séquence s’arrête à la première erreur. |
| `MOBILE`, `MOBILE TEST74` | Sur le S3, le profil reproduit les intervalles de 45 ms, 7,5 ms et 45 ms. Il vérifie la base GATT, écrit une valeur publique et la relit deux fois sur une liaison de 12 s environ. |
| `STATUS` | Affiche l’état, la phase et la dernière erreur. |
| `STOP` | Annule la recherche ou demande la fin de la liaison. Attendre `END` avant le prochain essai. |
| `PASSIVE 5`, `ACTIVE 10 125` | Conserve les scans de la V6. La page HTML V6 doit reconnaître `fw=ACTIVE7` pour accepter cette carte. |

Le S3 demande le PHY LE 1M, un intervalle initial de 60 ms (45 ms pour MOBILE, WEAK, QUICK et ENDURE), une latence nulle, une supervision de 4 s et un MTU ATT de 23. Il ne demande ni appairage ni chiffrement. Le test utilise des valeurs publiques. Dans les essais classiques CONNECT et LONG, le protocole GATT débute environ 300 ms après la connexion, puis le client attend 150 ms entre les opérations. NimBLE gère les requêtes de continuation en interne.

1. Avec `CONNECT`, découvrir tous les services primaires par Read By Group Type, puis repérer localement le service `82560001-35af-4a54-91e9-dc83052cd601` dans les réponses. Avec `LONG`, `DURABLE`, `UPDATE` et `UPDATE75`, rechercher ce service directement par son UUID de 128 bits au moyen de Find By Type Value.
2. Découvrir toutes les caractéristiques de ce service et sélectionner `82560002-35af-4a54-91e9-dc83052cd601`. Les propriétés requises sont Read et Write avec réponse.
3. Lire la valeur initiale. L’erreur `SAME_VALUE` évite de valider un test avec une valeur déjà présente.
4. Écrire la chaîne sans octet NUL et attendre l’acquittement.
5. Relire et comparer la longueur et chaque octet. Le critère de réussite est `END mode=CONNECT ok=1 verified=1` ou `END mode=LONG ok=1 verified=1` selon la commande choisie.

### Profil MOBILE

Vérifier que `STATUS` affiche `rev=7.5` et `mobile=1`. La commande `MOBILE` génère une valeur publique avec le préfixe `PUB-` et huit chiffres hexadécimaux aléatoires. Une valeur de 1 à 20 caractères ASCII imprimables peut être fournie, par exemple `MOBILE TEST74`. Choisir une valeur différente de celle déjà présente. Le central est toujours le S3 à l’adresse finissant par 06. Une validation sur téléphone reste un essai distinct.

1. Le S3 demande un intervalle initial de 45 ms et attend 400 ms avant de demander 7,5 ms. Les lignes `PARAM` doivent indiquer les valeurs brutes 36, puis 6, en unités de 1,25 ms. Un échec de changement d’intervalle interrompt le test.
2. À 7,5 ms, le S3 recherche tous les services primaires et vérifie la disposition des dix attributs attendus sur ce Wemos. Il découvre les caractéristiques GAP (handles 1 à 5) et du service privé (7 à 10). Le service GATT (6 à 6) ne contient que sa déclaration. Le S3 découvre ensuite le CCCD et lit le nom `WEMO8266`, l’apparence `0000` et le CCCD `0000`. Vérifier la ligne `MOBILE DB services=3 characteristics=3 descriptors=1 attributes=10`.
3. Le S3 demande de revenir à 45 ms, vérifie l’intervalle 36, lit la valeur initiale au handle 9, écrit la valeur de test avec réponse et compare chaque octet relu à la valeur transmise.
4. Au moins 12 s après l’événement de connexion, il relit la valeur, vérifie les paramètres de connexion et ferme la liaison. Chercher `MOBILE SUMMARY changes=2 db=1 first=1 final=1 held=1 interval=36`, puis `END mode=MOBILE ok=1 verified=1 held=1`. Les lignes `HOLD` indiquent le temps écoulé et le RSSI rapporté, sans décompte des paquets radio.

### Essai de 1 à 20 octets

Vérifier que `STATUS` affiche `rev=7.5` et `matrix=1`. Envoyer `MATRIX` sans argument puis démarrer les annonces connectables du Wemos dans les sept secondes. Le S3 emploie l’adresse finissant par 06 et demande un intervalle de 60 ms. Il découvre le service par son UUID de 128 bits, identifie la caractéristique et lit sa valeur initiale.

Pour chaque longueur de 1 à 20 octets, le S3 écrit une chaîne ASCII majuscule sans octet final nul, attend la réponse à l’écriture puis relit la valeur. La première lettre de chaque chaîne change. Le client laisse 150 ms de repos entre les opérations. La réponse doit correspondre à la longueur demandée et à chacun des octets envoyés avant le passage à la longueur suivante.

Chaque écriture est consignée sous `MATRIX WRITE`. La trace `MATRIX READ` doit indiquer `ack=1 equal=1`. Une séquence complète se termine par `MATRIX SUMMARY acks=20 reads=20 exact=20 bytes=210 total=20`, puis `END mode=MATRIX ok=1 verified=1`. Le total de 210 octets correspond à la somme des données comparées sur les 20 relectures. La lecture initiale en est exclue.

### Notifications et indications

Vérifier que `STATUS` contient `subscribe=1`. La commande `SUBSCRIBE` s’utilise sans argument. Le S3 emploie l’adresse de test finissant par 06 et un intervalle de 60 ms. Il découvre le service par son UUID de 128 bits, puis cherche la caractéristique et son descripteur de configuration client (CCCD, UUID 0x2902). Sur le Wemos prévu, les handles de valeur et de descripteur sont 9 et 10.

1. Le S3 écrit `01 00` sur le CCCD puis écrit sur la caractéristique les quatre caractères ASCII `Nxxx`, où `xxx` représente trois chiffres hexadécimaux aléatoires. Il attend la réponse à l’écriture et une notification contenant exactement ces quatre octets.
2. Il écrit `02 00` sur le CCCD, remplace le premier octet de la valeur par `I` puis attend la réponse à l’écriture et une indication contenant cette nouvelle valeur.
3. NimBLE prend en charge la confirmation ATT. Le S3 attend 350 ms après les deux événements attendus, écrit `00 00` sur le CCCD et demande la déconnexion après l’acquittement.

Le journal doit indiquer `NOTIFY` et `INDICATE` avec `equal=1`, puis `END mode=SUBSCRIBE ok=1 verified=1` avec `notify=1 indicate=1 unsubscribed=1`. Pour vérifier que la confirmation d’indication (opcode ATT 0x1E) est bien arrivée au Wemos, consulter les traces du serveur ou une capture radio.

### Essais de maintien et de changement d’intervalle

Pour ces essais, s’assurer que `STATUS` affiche `rev=7.5` et `update15=1`. Chacun accepte une valeur facultative de 20 caractères ASCII imprimables, par exemple `DURABLE 0123456789ABCDEFGHIJ`. À défaut, la carte tire 20 caractères hexadécimaux au hasard.

- Avec `DURABLE`, le Wemos doit accepter l’adresse finissant par 07, répéter les annonces ADV_IND et disposer d’au moins 30 s de liaison. Le S3 écoute passivement pendant sept secondes au maximum, puis cherche à se connecter pendant sept secondes au maximum. Le journal indique `FOUND`, puis `PARAM local=1` avec le numéro de handle et les paramètres de la connexion. Après la première relecture correcte, le S3 attend 25 s sans échange GATT, puis relit les 20 octets. Vérifier que `RECHECK after_ms` atteint 25 000, que `RESTORE` indique `rc=0` et que `END mode=DURABLE ok=1 verified=1 held=1` apparaît. Un intervalle de 60 ms correspond à environ 417 périodes en 25 s. Il faut des traces radio pour compter les paquets réellement reçus.
- Avec `UPDATE`, `UPDATE75` ou `UPDATE15`, le S3 demande le nouvel intervalle 300 ms après la première relecture. Les intervalles bruts affichés dans `INTERVAL_REQUEST` et `PARAM` sont exprimés par pas de 1,25 ms. La valeur 48 correspond à 60 ms, 36 à 45 ms, 60 à 75 ms et 12 à 15 ms. Le S3 enregistre `INTERVAL_RESULT`, contrôle l’intervalle dans le descripteur NimBLE puis demande la dernière relecture 450 ms plus tard. Un refus explicite entraîne une tentative de relecture sur l’ancienne liaison et un échec de l’essai. Le succès demande `ok=1 verified=1` et `updated=1` sur la ligne `END`.

### Taille des requêtes

Les essais à 20 octets exigent un Wemos capable de recevoir une trame complète de 296 µs. Le mode `CONNECT` conserve les requêtes courtes. Les tailles suivantes incluent les quatre octets L2CAP dans la charge utile LL. Elles concernent le sens S3 vers Wemos et une liaison LE 1M sans chiffrement.

| Requête | Octets ATT | Charge utile LL | Temps radio |
| --- | ---: | ---: | ---: |
| Découverte des services primaires | 7 | 11 | 168 µs |
| Découverte du service par UUID en mode `LONG` | 23 | 27 | 296 µs |
| Découverte des caractéristiques | 7 | 11 | 168 µs |
| Lecture | 3 | 7 | 136 µs |
| Écriture avec réponse, 4 caractères | 7 | 11 | 168 µs |
| Écriture avec réponse, 5 caractères | 8 | 12 | 176 µs |
| Écriture avec réponse, 20 caractères en mode `LONG` | 23 | 27 | 296 µs |

En mode `LONG`, la valeur de 20 octets entre dans une seule requête Write Request avec un MTU de 23. Le S3 n’utilise aucune procédure Prepare Write ou Execute Write. Les deux lectures sont des Read Request ordinaires. La taille initiale dépend de la valeur présente sur le Wemos avant l’écriture. Les procédures de contrôle de la liaison restent gérées par le contrôleur.

## Interprétation des traces

`CONNECTED` signale l’événement de connexion du contrôleur. `LINK_ESTAB` documente la synchronisation lorsque le contrôleur la signale. Une déconnexion `hci=62` indique un échec d’établissement. Dans les événements GATT, `rc=14` indique la fin normale d’une découverte. `raw` contient les octets en hexadécimal. Les messages `UPDATE` décrivent les changements de PHY, de taille de paquets ou de MTU.

Chaque opération GATT dispose de 4,8 s. Le S3 demande la fermeture au plus tard à 14,8 s en mode `QUICK`, `CONNECT`, `LONG` ou `LINK`, à 21 s pour les trois modes de changement d’intervalle et `SUBSCRIBE`, à 23 s en mode `MATRIX`, à 24 s en mode `MOBILE` ou `WEAK`/`WEAK12` et à 48 s en mode `DURABLE`. En cas de blocage, une minuterie indépendante redémarre le S3 cinq secondes après cette limite.

## Compilation hors ligne

Sous PowerShell 7.4 ou version ultérieure, installer au préalable le paquet de cartes Arduino ESP32 3.3.12 avec sa chaîne de compilation Xtensa 2601 et esptool 5.3.1 dans Arduino15. Conserver ensemble `WemoLink`, `build.ps1` et `verify.ps1`. Depuis ce répertoire, exécuter `& .\build.ps1`. Le script appelle directement les outils du paquet en suivant les paramètres de sa recette de compilation. Aucun port série n’est utilisé.

Le profil retenu est ESP32S3 Dev Module, 240 MHz, 16 Mo, DIO à 80 MHz, partitions `default_16MB`, avec PSRAM désactivée et sans CDC au démarrage. Le fichier `output\WemoLink.bin` correspond à l'application de la première partition OTA à l'adresse 0x10000. Utiliser cette adresse uniquement si la table et le slot de démarrage de la carte correspondent. Le fichier fusionné couvre toute la mémoire et remplace également les données persistantes.

`& .\verify.ps1` vérifie hors ligne les UUID, la cible, le mode de flash, la partition et la présence des composants aux offsets attendus dans l’image fusionnée. La validation de l’échange radio nécessite le banc.

## Configuration du S3 sur pont UART

Le profil vise un ESP32-S3 à quartz de 40 MHz et flash de 16 Mo, avec console UART0 via le pont CH343. Les 8 Mo de PSRAM de cette carte restent inutilisés. Le script sélectionne directement la table fournie dans le paquet Arduino sous le nom de fichier default_16MB.csv. Le chargeur de démarrage S3 est à 0x0. La table de partitions default_16MB est à 0x8000, le bloc OTA boot_app0.bin à 0xe000 et l'application à 0x10000. Ne programmer que l'application si le chargeur, la table et la sélection OTA du matériel existant sont compatibles. L'image fusionnée de 16 Mo écrase également les autres partitions. Pour éviter une course de connexion, vérifier que les centraux C5 et C6 sont au repos et que le téléphone ne tente pas de se connecter au Wemos. Le mode GATT filtré sur l'adresse 02 ne convient pas à ce S3.
