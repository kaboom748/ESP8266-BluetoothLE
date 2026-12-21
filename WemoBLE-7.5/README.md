# WemoBLE 7.5 sur Wemos D1 mini

Le Wemos est le périphérique Bluetooth LE expérimental. Les ESP32-C5, C6 et S3 servent de clients indépendants pour les essais. Le téléphone peut remplacer l’un ou l’autre dans nRF Connect. Le client ESP32-S3 sur COM27 a remplacé le C6 sur COM29. Les quatre cartes ont été programmées et vérifiées. Le S3 est connecté par son UART0 avec VirtualHere. L’ancien programme du C6 n’a pas été sauvegardé.

Ouvrir **Rapport-7.5.html** pour les mesures de connexion, de cadence et de portée. Les journaux et les outils de vérification se trouvent dans `bench75` et `v75audit`.

## Réglage d’émission installé

Le profil renforcé utilise les mots PBUS de la routine normale d’émission de la ROM pour les destinations 2 et 7. Les valeurs sont 1 et 95. Le signal GFSK est produit par les échantillons I/Q. Les tonalités des deux NCO restent coupées, le champ ASK de leur générateur ne module donc pas ces paquets. Le réglage APWR 0 donne un octet analogique de 0 sur cette carte. L’ancien octet 192 correspond à APWR 127. À rayon identique, le changement d’octet seul n’a apporté aucun gain reproductible. La sélection du chemin radio et l’augmentation du rayon donnent ensemble un gain relatif d’environ 7 dB sur les trois canaux d’annonce.

Le démarrage sélectionne TXPATH ROM, APWR 0 et TXIQ 40. Le logiciel limite le rayon à la plus petite marge entre les axes I et Q et leurs bornes 0 et 127. Le centre 88/51 donne ainsi un rayon effectif de 39. Le champ txiq de STATUS est la consigne et radius la dernière amplitude calculée. Le panneau utilise cette configuration dès la prochaine commande PHONE. Il n’ouvre aucun canal audio.

Pour revenir temporairement au niveau de référence, envoyer successivement `TXPATH IQ`, `APWR 127` et `TXIQ 26` dans un terminal série à 115200 bauds lorsque le Wemos est au repos. Un redémarrage rétablit le profil renforcé. Les mesures au HackRF sont relatives et ne définissent ni une puissance maximale absolue ni une limite réglementaire.

## Campagnes à 10 m

Le S3 et le C6 avaient chacun leur antenne intégrée au même emplacement derrière des murs. Les essais sont séparés par carte et par profil. Le journal de deux minutes du S3 est s3Long1.log. Deux paires de lignes ont transité par morceaux via VirtualHere. reorderS3.py reconstitue s3Ordered.log en vérifiant les identifiants et les temps de la carte. Le vérificateur d’endurance contrôle ensuite les 120 paires de transactions.

```powershell
python -B bench75/reorderS3.py
python -B v75audit/verify_endurance.py bench75/s3Ordered.log --cycles 120 --central S3
python -B v75audit/verify_endurance.py bench75/s3Run.log --cycles 30 --central S3
python -B v75audit/verify_quick.py bench75/final100.log
python -B v75audit/verify_endurance.py bench75/final60.log --cycles 60 --central C5
python -B bench75/radio_summary.py bench75/s3Ordered.log bench75/s3Air.npz
python -B bench75/radio_summary.py bench75/final60.log bench75/finalAir.npz
python -B v75audit/verify_quick.py "bench75/compareB*.log" --count 5 --central S3
```

La dernière commande retourne 1 en raison des échecs de connexion à distance. Les quatre séries ont donné respectivement 4, 4, 3 et 3 succès sur cinq. Les séries 1 et 4 utilisent la référence. Les séries 2 et 3 utilisent le profil renforcé. Le journal pathS3Full.log contient les mesures passives. Le balayage actif complet a été repris dans activeS3.log. Les lignes RESULT utilisent le total du contrôleur et les valeurs RSSI intactes. Une ligne série manquante n’est pas assimilée à une perte radio.

Pour les essais avec les cartes actuellement branchées, exécuter une commande à la fois depuis la racine extraite.

```powershell
python -B bench75/quick75.py s3Test --central COM27 --count 5
python -B bench75/run75.py s3Essai --central COM27 --seconds 120
python -B bench75/pathS3.py trajetS3
python -B bench75/compareS3.py niveaux --count 5
python -B bench75/txS3.py radioS3 --channels 37 38 39 --seconds 4 --levels 26 40 26 --apwr 127 0 127 --profiles IQ ROM IQ
```

La dernière commande nécessite le HackRF. Dans levelsS3.jsonl, le niveau d’une série est la médiane de la puissance intégrée à ±750 kHz autour du centre du canal sur les annonces décodées. Les valeurs power_db ont une référence numérique arbitraire. Comparer uniquement deux réglages d’un même canal à gain de réception inchangé. La différence entre le profil renforcé et la moyenne des deux références vaut environ +7,03, +7,09 et +7,03 dB sur 37, 38 et 39. Le HackRF n’a pas saturé sur les trames retenues.

Le profil renforcé a été testé sur le C5 pendant une minute et sur le S3 pendant deux minutes. La campagne de 30 minutes et les extraits early, middle et late utilisent la version initiale 7.5 avant le changement d’émission. L’archive inclut le programme Wemos actuellement installé, les sources des clients et les journaux de test.

## Essai avec le téléphone

1. Fermer les moniteurs série de COM37. Ouvrir **WemoBLE-Mobile-7.5.html** dans Chrome ou Edge. Cliquer sur **Choisir le port du Wemos** puis sélectionner COM37. Le panneau utilise la liaison série USB. Le téléphone assure la connexion radio.
2. Cocher **Relancer les annonces pendant 5 minutes** et cliquer sur **PHONE · 3 canaux**. Le Wemos annonce WEMO8266 sur les canaux 37, 38 et 39.
3. Sur le cell, lancer SCAN dans nRF Connect et appuyer sur CONNECT sans appairage. Dans **CLIENT**, ouvrir le service `82560001-35af-4a54-91e9-dc83052cd601`, puis faire READ sur `82560002-35af-4a54-91e9-dc83052cd601`. La présence de 1800 et 1801 dans SERVER ne suffit pas à établir que le service distant a été découvert.
4. Écrire une courte valeur de test avec réponse, puis la relire et comparer les octets. Se déconnecter et se reconnecter une fois sans toucher au Wemos. La commande PHONEAUTO redémarre les annonces après la déconnexion tant qu’il reste du temps. Le client doit initier une nouvelle connexion.
5. Pour la portée, distinguer un départ directement à 10 m et un départ près de la carte suivi d’un éloignement. Noter l’emplacement, les obstacles et le dernier READ réussi. Un essai réussi en s’éloignant ne garantit pas l’établissement du lien au même endroit.
6. Terminer avec DISCONNECT, **STOP · Arrêter** puis **Fermer le port**.

La fenêtre de cinq minutes est comptée depuis le lancement de PHONEAUTO. Elle ne coupe pas une liaison déjà établie. La commande PHONE reste disponible pour une seule tentative de liaison avec deux minutes d’annonces au maximum. Une erreur matérielle ou STOP bloque la relance. Une ligne ADV7 signale la réception d’une demande. Le verdict de lecture vient de la valeur reçue par le client.

### Limites

Un seul client, LE 1M, MTU ATT 23, valeur de 1 à 20 octets pour les essais du panneau. L’attribut 9 accepte la lecture et l’écriture avec ou sans réponse, les notifications et les indications. L’attribut 10 est le descripteur de configuration du client. Le profil est sans appairage et sans chiffrement. N’y mettre que des données publiques. Les essais QUICK et ENDURE se concentrent sur les lectures et écritures avec réponse. Ils ne couvrent pas tous les profils, tous les téléphones ni toutes les fonctions Bluetooth LE.

## Vérifier les résultats hors ligne

Depuis la racine extraite, avec Python 3.11 ou plus récent et NumPy pour les extraits radio, exécuter les commandes suivantes. Elles n’ouvrent aucun port.

```powershell
python -B v75audit/verify_quick.py bench75/close100.log
python -B v75audit/verify_endurance.py bench75/close1800.log
python -B bench75/radio_summary.py bench75/close1800.log bench75/early.npz bench75/middle.npz bench75/late.npz
python -B -m unittest discover -s v75audit
$env:WEMOBLE_TEST_LOGS = (Resolve-Path bench75).Path
node --test test_panel.cjs
```

Le dernier test utilise Node.js 20 ou plus récent, une liaison série simulée et le rejeu de deux journaux. Le panneau réel exige un navigateur avec Web Serial. Pour régénérer le rapport, utiliser `python -B bench75/report75.py` dans une copie extraite. Le fichier Rapport-7.5.html sera remplacé.

Le contrôle négatif `python -B v75audit/verify_quick.py bench75/far5.log` doit renvoyer le code 1. La trace est cohérente et les cinq connexions à distance ont échoué. L’essai de 30 secondes du C6 s’est arrêté avant le début de la boucle. Pour le contrôle du C5 sur 30 secondes, utiliser `python -B v75audit/verify_endurance.py bench75/c5short.log --cycles 30`.

Le HackRF est en réception seule. Trois séries d’extraits I/Q centrés sur les trames du banc avec CRC valide permettent de revoir le signal. Le délai estimé se mesure de la fin du CRC au début du préambule de la réponse, en supposant des échantillons continus à 8 Méch/s. La résolution nominale est de 0,125 µs. Le décodeur retient la première paire compatible avec la séquence et l’acquittement pour chaque événement. Il vérifie aussi la correspondance des données avec le C5 et l’ordre des opérations vu par le Wemos. Les absences du récepteur de mesure restent indéterminées. Le HackRF ne fournit pas une mesure étalonnée de conformité. La qualification Bluetooth reste à faire.

## Autres essais sur le banc de référence

Les scripts ci-dessous concernent le montage précédent. Ils identifient le Wemos sur COM37, le C5 sur COM36 et le C6 sur COM29. Ils utilisent le port série à 115200 bauds et les adaptateurs USB détectés sur ce banc. La pile Bluetooth de Windows n’intervient pas. Python nécessite pySerial, fourni ici par le paquet Arduino ESP8266 installé. Laisser les cartes au repos, fermer le panneau et les autres moniteurs, puis choisir un nom alphanumérique inédit à chaque essai. Le journal est créé dans `bench75`.

```powershell
python -B bench75/quick75.py controle100 --central COM36 --count 100
python -B bench75/run75.py continu1800 --central COM36 --seconds 1800
python -B bench75/path75.py distanceA
python -B bench75/quick75.py controleC6 --central COM29 --count 5
```

- QUICK se connecte et écrit une valeur de neuf octets à l’attribut connu 9 avant de la relire et de se déconnecter. Une réussite au premier essai exige une seule demande reçue et aucune relance de connexion signalée par le contrôleur. Des retransmissions de paquets restent possibles.
- ENDURE fait la découverte GATT, puis alterne écriture avec réponse et relecture une fois par seconde. Les échéances sont calculées sur le contrôleur. Une fin à l’échéance suivante ou après celle-ci compte comme tardive. La liaison doit tenir pendant la dernière seconde entière.
- Pendant ENDURE sur le C5, on peut lancer dans un autre terminal `python -B bench75/sample75.py extrait.npz --live bench75/continu1800.log --count 222` avec un HackRF libre et la DLL de SDRangel dans son répertoire d’installation habituel. Donner un nouveau nom de sortie et laisser au moins 30 s avant la fin du test. L’outil exige le lien du banc avec les 37 canaux et l’intervalle de 45 ms, sans changement de paramètres.
- Le script path75 écoute les mêmes annonces sur les deux ESP32. Le test SEND utilise un canal à la fois. PHONE utilise les trois. SCANADV filtre les demandes du C6 et rétablit le filtre du C5 en fin d’essai. Pour isoler l’effet du trajet, répéter les mesures avec le même C6 à proximité en conservant son orientation.

## Sources et images installées

Le répertoire ESP8266 comprend le sketch WemoSolo, les tests C++17 et rebuild.py. L’image programmée à l’adresse 0x0 se trouve dans firmware/WemoSolo.bin. Pour la reconstruire, utiliser `python -B ESP8266/rebuild.py` avec le paquet Arduino ESP8266 3.1.2, le SDK NONOSDK22x_190703 et les outils indiqués dans le script. Ce profil utilise un processeur à 160 MHz et 48 Kio d’IRAM. Les autres configurations ne sont pas validées.

Les dossiers ESP32-C5 et ESP32-C6 contiennent les sources WemoLink et leurs scripts de compilation et de vérification sous PowerShell 7 avec le paquet Arduino ESP32 3.3.12. Le répertoire ESP32-S3 contient le client pour UART0 à 240 MHz et flash 16 Mo DIO 80 MHz. Sa PSRAM est inutilisée. Le S3 utilise les mêmes adresses de programmation que le C6. Les applications sont installées à l’adresse 0x10000. Pour le C6, le chargeur, la table de partitions et les données de démarrage ont aussi été programmés et vérifiés aux adresses 0x0, 0x8000 et 0xE000. Les images des ESP32 contiennent des chemins de compilation locaux. Seuls leurs sources et scripts sont distribués ici.

| Image installée | Octets | SHA-256 |
|---|---:|---|
| Wemos | 355152 | `97e66c598856b5877d1588d2f0bc43538709e491919fb0e4987bdef60bbb1f28` |
| Application C5 | 748400 | `7939205be6bf3aa804f851474facdf10dfef02f52c304a7d73c9b7fee711487b` |
| Application C6 | 687344 | `52f7e239347534648f2f6d7f0a9503b82aed8acded664a7d8e15793729ec2426` |
| Application S3 | 545760 | `c2ca3eaac2659862a258885d1c957b9c6755866d0d4e4ac895c85461aafed550` |

Les empreintes des fichiers de cette distribution figurent dans SHA256SUMS.txt.
