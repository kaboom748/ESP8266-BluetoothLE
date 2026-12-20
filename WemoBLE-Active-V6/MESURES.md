# WemoBLE Active V6 — mesures du 20 décembre 2026

## Endurance

Le Wemos D1 mini équipé d’un ESP8266EX à quartz de 26 MHz et flash de 4 Mo exécute la transaction complète. L’ESP32-C5 utilise la découverte active du contrôleur fourni par Espressif avec NimBLE. Les deux cartes utilisent leurs antennes, sans liaison SPI. L’ordinateur demande une série par le port série à 115 200 bit/s et lit les résultats. Il ne produit aucune réponse dans le chemin critique.

Sept séries de 170 événements sur les canaux 37, 38 et 39, avec un nouveau nom ASCII par série. Le nom de 23 caractères est placé exclusivement dans la réponse. La balise initiale ne contient que les trois octets d’indicateurs 02 01 04. Le C5 relance la découverte toutes les 143 ms pour limiter l’effet du cache des réponses. Les rapports répétés sont comptés.

| Série | Annonces reçues par le C5 | Demandes validées par le Wemos | Réponses émises | Noms reçus exactement par le C5 |
|---|---:|---:|---:|---:|
| 1 | 153 | 151 | 151 | 145 |
| 2 | 159 | 152 | 152 | 147 |
| 3 | 152 | 148 | 148 | 146 |
| 4 | 155 | 151 | 151 | 143 |
| 5 | 158 | 154 | 154 | 150 |
| 6 | 156 | 153 | 153 | 149 |
| 7 | 158 | 156 | 156 | 145 |
| **Total** | **1 091** | **1 065** | **1 065** | **1 025** |

Les 1 190 événements ont produit 3 570 annonces. Le C5 écoute successivement les canaux. Les 1 091 rapports d’annonce ne permettent donc pas de compter les requêtes réellement émises. Le rapport de 1 025 noms exacts pour 1 065 réponses envoyées vaut **96,24 %**. Cette mesure agrégée inclut les pertes radio et les choix du contrôleur. Les 40 réponses manquantes n’ont pas été attribuées à une cause précise.

Distribution des réponses envoyées par le Wemos, 439 sur le canal 37, 378 sur le canal 38 et 248 sur le canal 39. Aucun abandon à l’étape 6 pour une requête validée, aucune erreur de restauration et aucune perte signalée par la file série du C5. Un paquet absent ou rejeté avant validation ne figure pas parmi les 1 065.

## Chronométrage du Wemos

Temps issus du compteur CPU à 160 MHz nominaux sur les 1 065 réponses. Le temps txrx s’arrête après la commande du diviseur. Il exclut l’attente et la vérification de verrouillage. La capture démarre à 142 µs de la fin prévue de l’annonce et dure 192 µs.

| Étape | Minimum | Médiane | Maximum |
|---|---:|---:|---:|
| Configuration RX et écriture du diviseur | 24,95 µs | 24,95 µs | 24,95 µs |
| Écriture du diviseur de retour TX | 9,87 µs | 9,87 µs | 9,87 µs |
| Recherche de phase, démodulation et validations | 92,14 µs | 94,58 µs | 95,21 µs |
| Configuration analogique TX | 14,29 µs | 14,29 µs | 14,29 µs |
| Marge avant appel à la boucle TX | 14,10 µs | 14,80 µs | 17,33 µs |

La marge est interne au programme. La mesure du délai réel entre trames est effectuée indépendamment ci-dessous.

## Mesure radio indépendante

Trois séries distinctes de 32 événements chacune, avec le HackRF Pro en réception seule sur un canal à la fois. Échantillonnage à 8 Méch/s, fréquence centrale 1 MHz sous la cible, gains LNA 16 et VGA 16, amplificateur et alimentation d’antenne désactivés. Les données radio retenues incluent adresse d’accès et CRC vérifiés. Le programme n’ajuste pas la phase en fonction du résultat du CRC.

| Canal observé | Nom demandé | ADV_SCAN_IND | SCAN_REQ | SCAN_RSP | Triplets complets |
|---|---|---:|---:|---:|---:|
| 37 | WEMO8266 | 32 | 32 | 32 | 32 |
| 38 | BLUE-8266 | 31 | 9 | 7 | 7 |
| 39 | ABCDEFGHIJKLMNOPQRSTUVWXYZ | 32 | 9 | 9 | 9 |

Sur les 48 triplets complets, l’intervalle mesuré entre la fin de SCAN_REQ et le début de SCAN_RSP va de **149,750 à 150,125 µs**, médiane 149,9375 µs. La grille temporelle est de 0,125 µs et la médiane peut tomber entre deux pas. Deux requêtes du canal 38 n’ont pas de réponse décodée dans cette capture. L’absence de décodage sur le HackRF ne prouve pas l’absence d’émission. Le canal et les gains sont fixes par acquisition. Ni le débit applicatif, ni la portée, ni la conformité complète du PHY ne sont mesurés ici.

## Contrôles

- C5 en écoute passive, 21 annonces remontées, aucune réponse émise par le Wemos.
- Filtre PEER réglé sur une autre adresse, 20 trames refusées à l’étape adresse et aucune réponse émise.
- Même filtre avec DISCOVER, 25 réponses émises et 23 noms exacts remontés par le C5. Aucune adresse de scanner publiée dans le journal de ce mode. Essai effectué avec le C5, sans téléphone physique.
- Quatre commandes invalides refusées. SEND de la V5 a terminé huit événements et le C5 a reçu le nom attendu. LISTEN de la V5 a achevé une seconde d’écoute et décodé 16 annonces avec CRC correct. Aucun émetteur de référence V5 n’était actif pour ce dernier essai.
- STOP a rendu la main en 33,02 ms observées sur le PC lors d’un essai. Ce point de mesure ne garantit pas une borne maximale. À la fin, le Wemos indique safe=1, active=0, mode=0 et le C5 indique scan=0, active=0, error=0.

Les deux images ont été programmées par esptool avec vérification d’écriture. La vérification hors ligne est fournie dans verify.py. Le répertoire logs contient les rapports série, les trames radio décodées et les mesures des contrôles. Les archives ne contiennent aucune lecture de la flash d’origine.

