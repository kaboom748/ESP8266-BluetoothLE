# WemoBLE Active V6

Un seul Wemos D1 mini émet une annonce Bluetooth LE, écoute la requête de découverte, vérifie son contenu et envoie le nom demandé. La transaction radio est gérée sur l’ESP8266EX à 160 MHz. L’ESP32-C5 sert de scanner de référence indépendant. Aucun fil SPI, aucun coprocesseur et aucune intervention du PC entre les paquets.

**Portée actuelle** — Découverte active classique, LE 1M, canaux 37, 38 et 39, annonces non connectables. Le nom arrive dans la réponse de découverte. Un scanner passif ne reçoit que les indicateurs. La V6 ne permet pas encore une connexion, des services GATT, un appairage ou un échange de commandes applicatives. Les données de découverte sont publiques.

## Essai rapide

Les deux cartes du banc sont déjà programmées. Ouvrir **WemoBLE-Active.html** dans Chrome ou Edge sur ordinateur. Fermer les autres onglets ou moniteurs utilisant ces ports. La page fonctionne localement à 115 200 bit/s.

1. Connecter le Wemos, COM27 sur le banc. Attendre l’état prêt.
2. Pour le test à deux cartes, connecter aussi le C5 sur COM4. Choisir les trois canaux, un nom ASCII et 100 événements. Cliquer sur **Tester les deux cartes**.
3. Le C5 démarre une découverte active limitée dans le temps. Le Wemos annonce ses indicateurs, reçoit la demande du C5 et envoie le nom uniquement dans sa réponse. Comparer les requêtes validées, les réponses émises, les rapports reçus et les noms exacts. Les doublons comptent.
4. Pour un téléphone, seul le Wemos est requis. Choisir les trois canaux, un nom distinctif et 200 événements, puis cliquer sur **Rendre visible aux téléphones**. Lancer une recherche active dans une application de scan BLE. Rechercher le nom ou l’adresse de laboratoire `C2:82:66:BE:EF:01` si le système la présente. Les résultats peuvent être mis en cache. La liste d’appairage du téléphone ne constitue pas un test de découverte active.
5. Chaque série s’arrête à son terme. Utiliser **Stop** pour l’écourter. La commande STOP est traitée entre les événements. Un arrêt du navigateur ne remplace pas cette commande.

Le mode ouvert a été contrôlé avec le scanner C5. La compatibilité avec un téléphone physique reste à vérifier. La logique de l’interface a été simulée hors ligne. Les mesures sur cartes utilisent directement le même protocole série.

## Commandes

Envoyer une ligne ASCII terminée par LF. Utiliser un port par carte.

| Carte | Commande | Effet |
|---|---|---|
| Wemos | `NAME WEMO8266` | Configure le nom, de 1 à 26 caractères ASCII |
| Wemos | `SCANADV 0 100` | 100 événements sur les trois canaux. Réponses limitées à l’adresse PEER |
| Wemos | `DISCOVER 0 200` | Répond à tout scanner qui s’adresse à cette balise avec une trame valide |
| Wemos | `PEER C28266BEEF02` | Adresse du C5 en ordre d’affichage, filtre des modes SCANADV et LISTEN |
| Wemos | `DATA 020104` ou `DATA -` | Données publicitaires brutes ou vides. Utiliser NAME pour revenir à un nom |
| Wemos | `SEND 0 8` | Annonces classiques non scannables de la V5 |
| Wemos | `LISTEN 38 5` | Réception V5 pendant cinq secondes, sur un canal et pour le correspondant choisi |
| C5 | `ACTIVE 18 125` | Découverte active pendant 18 s avec redémarrage par tranches de 125 ms |
| C5 | `PASSIVE 10` | Écoute passive pendant 10 s |
| Les deux | `STATUS` et `STOP` | État et arrêt local |

Pour les commandes du Wemos, remplacer le canal 0 par 37, 38 ou 39 pour ne tester qu’une fréquence. Les séries SCANADV et DISCOVER acceptent 1 à 600 événements espacés d’environ 125 à 135 ms. Le C5 accepte 1 à 30 s. L’interface limite le banc à 180 événements par clic. Attendre la fin du Wemos avant toute autre commande, toute entrée pendant l’attente interrompt la série.

Avec NAME, l’annonce porte les trois octets `02 01 04` et la réponse porte le champ Complete Local Name. Pour DATA, placer les indicateurs en première position s’ils sont présents. Les autres champs vont dans la réponse, dans la limite de 31 octets. La commande DATA? indique la durée du format SEND de la V5.

Le C5 utilise une liste d’acceptation limitée au Wemos et démarre au repos. Son firmware WemoActive remplace l’ancien WemoScanner. Les commandes de balise REPLY et RAW du C5 appartiennent au kit V5. Les deux adresses statiques sont réservées au banc. Ne pas démarrer plusieurs balises avec cette même adresse. Le filtrage par adresse et le CRC ne constituent pas une authentification.

## Architecture et temps de réponse

La V5 attend une détection d’énergie puis acquiert jusqu’à 409,6 µs à 20 Méch/s. La V6 conserve ce mode pour LISTEN. Dans une transaction de découverte active, l’instant attendu de la requête est connu à partir de la fin de l’annonce. La V6 utilise donc une capture programmée, sans abaisser l’horloge.

1. Le SDK règle et relit les deux mots de synthèse propres au canal et à la carte. L’émission utilise le centre du canal. La réception utilise un oscillateur local 1 MHz plus bas. La fonction interne `g_phyFuns[56]` réapplique le mot prévu sans relancer la calibration complète pendant cet aller-retour de 1 MHz. Le programme contrôle le verrouillage et les trois octets du diviseur.
2. Le Wemos envoie `ADV_SCAN_IND` par injection I/Q directe sur PBUS à 2 Méch/s. La réponse est déjà calculée et conservée dans une autre zone mémoire.
3. À 142 µs de la fin de l’annonce, E20 démarre 7 680 acquisitions de mots I10/Q10 à 40 Méch/s. La fenêtre dure 192 µs. Le bloc reste inaccessible pendant l’acquisition. La fin et le nombre de mots sont vérifiés avant lecture. Il s’agit d’une acquisition matérielle bornée. L’émission demeure pilotée par le CPU.
4. Le synthétiseur revient à la fréquence d’émission pendant la démodulation. Un discriminateur compare deux différences complexes successives sur un symbole. L’alignement se fait sur l’adresse d’accès sans utiliser le CRC pour choisir la phase. Le Wemos vérifie les 32 bits de l’adresse d’accès, le type SCAN_REQ, la longueur, l’adresse de destination, le filtre éventuel et le CRC24 après déblanchiment.
5. La réponse `SCAN_RSP` est planifiée en cycles CPU à partir de la position mesurée de la requête, avec compensation du délai du chemin d’acquisition. Une réponse hors délai est abandonnée. La journalisation se fait après les trois canaux.

La boucle du SDK et les registres internes sont expérimentaux. Les protections vérifient le profil du SDK, la ROM et la position du tampon à `0x3ffe8000`. Le test s’arrête si une restauration échoue. Avec `safe=0` ou une erreur RF, ne pas poursuivre la série et vérifier le montage et le binaire.

### Lecture du journal

| Indicateur | Interprétation |
|---|---|
| stage 1 ou 2 | Aucune adresse d’accès complète reconnue. Fréquent quand le C5 écoute un autre canal |
| stage 3 à 5 | En-tête, adresse ou CRC refusé |
| stage 6 | Requête valide, aucune réponse envoyée à temps |
| stage 7 | Requête validée et forme d’onde envoyée par le Wemos |
| slack | Cycles restants juste avant l’appel à la boucle d’émission, diviser par 160 pour les µs |
| event=2 et event=4 | Rapports NimBLE d’annonce scannable et de réponse de découverte |
| raw | Données publicitaires ou données de réponse en hexadécimal, sans en-tête radio |
| drop | Rapports perdus dans la file série du C5 |

La réception d’un nom exact sur le C5 fournit une confirmation indépendante. Le compteur stage 7 et la marge interne ne mesurent pas l’instant d’arrivée radio. Voir **MESURES.md** pour les mesures au HackRF.

## Compilation sous Windows

Les binaires fournis ont été produits avec les outils des paquets de cartes Arduino, via les scripts locaux. Installer les versions indiquées dans Arduino IDE. Conserver l’arborescence complète et lancer les commandes à la racine du kit avec Python 3.

| Réglage | Wemos | C5 |
|---|---|---|
| Sketch | WemoSolo/WemoSolo.ino | c5/WemoActive/WemoActive.ino |
| Carte | LOLIN(WEMOS) D1 R2 & mini, ESP8266EX, quartz 26 MHz | ESP32C5 Dev Module |
| Core | ESP8266 Community 3.1.2 | Espressif 3.3.12 |
| CPU | 160 MHz | 240 MHz |
| Flash | 4 Mo, FS 1 Mo, DIO 40 MHz | 8 Mo, DIO 80 MHz, default_8MB |
| Paramètres | 48 Kio IRAM, cache 16 Kio, sans second tas, NONOSDK22x_190703 | PSRAM et USB CDC au démarrage désactivés |
| Construction | `python build.py WemoSolo` | `python c5/build.py C5` |

Les scripts de compilation ne programment aucune carte. Le résultat Wemos est dans `build/WemoSolo.bin`, celui du C5 dans `c5/build/C5/release`. Pour reproduire ce banc, préférer les scripts. La compilation par le bouton de l’IDE n’a pas été validée séparément. Les symboles internes et la disposition de la mémoire dépendent de la version du core.

Les images prêtes à l’emploi se trouvent dans **firmware**. L’image Wemos va à 0x0. Pour un C5 avec le même partitionnement, l’application seule va à 0x10000. L’image fusionnée C5 à 0x0 est destinée à une installation complète et remplace aussi le chargeur et les partitions. Vérifier la puce avant écriture. Le banc utilise esptool à 115 200 bit/s. Aucune modification des pilotes n’est requise.

## Vérification hors ligne

Exécuter `python verify.py` depuis le dossier décompressé. Ce programme utilise uniquement la bibliothèque standard de Python, vérifie les empreintes, recalcule les CRC des paquets retenus et confronte les rapports série aux noms attendus. Les JSON enregistrent les trames radio décodées et les temps. Ils ne contiennent pas les captures I/Q continues.

Les sources de l’analyse radio dans **analyse** nécessitent NumPy. Le fichier aircheck.py prend en entrée un enregistrement I/Q signé sur 8 bits à 8 Méch/s centré 1 MHz sous le canal visé. Il ne pilote pas le HackRF.

Référence de protocole — [Bluetooth Core, volume 6, partie B, Link Layer](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core_v7.0/out/en/low-energy-controller/linklayer-ll--specification.html). Ce prototype ne constitue pas une qualification Bluetooth.

