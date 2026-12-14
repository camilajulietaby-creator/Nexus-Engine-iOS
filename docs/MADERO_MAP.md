# Puerto Madero map manifest (Madero Express)

Builder: `Editor::buildPuertoMadero` in `editor/EditorMadero.cpp` (action `template.madero`, saves `Scenes/PuertoMadero.nxscene`). Tests: `tests/madero_tests.cpp` (`// ---- map ----`).
World axes: **x = west -> east (0..~550 walkable, 600 terrain tile)**, **z = north -> south (0..450)**, y up, ground y = 0 (the reserve terrain varies between about +1 and -1 m; markers carry the right y).
Every name below is EXACT and unique in the scene (the test fails on a missing or duplicated one). Marker objects are empties (no components) unless noted; positions are world positions.

## Zones (west -> east)
| x range | zone |
|---|---|
| -1.5 | invisible boundary wall "Limite oeste" (also "Limite este" x=549, "Limite norte" z=-1.5, "Limite sur" z=451.5; 40 m tall, 3 m thick) |
| 0..8 | backdrop buildings ("Edificio oeste NN", solid) |
| 8..22 / 22..48 / 48..70 | west sidewalk (trees x=12.5, lamps x=20) / **Av. Alicia Moreau de Justo** asphalt (centre line x=35, crosswalks "Cebra" at z=60,170,280,390; bike lane x=48..51.5) / east sidewalk (trees, benches x=63, choripan cart 01) |
| 68..93 | **8 galpones** (real models: a 40, b 48, c 32, d 40 m long x 20 m deep + awnings to x=93.2; front = +Z so placed yaw 90, fronts face the dique). Box colliders x 70..90 (the facades are zero-thickness). z centres 36.5, 79.5, 146.5, 189.5, 266.5, 306.5, 372, 420; 6 m alleys at z=60 and z=170 (crossings) and an open 243 gap |
| 90..108 | Paseo de los Diques (west promenade, lamps x=104, EcoBici stations, restaurant markers x=95.5) |
| 108..168 | **Diques** (water x 108..168): Dique 4 z 15..105, Dique 3 z 125..215, Dique 2 z 235..325, Dique 1 z 345..435 (6.5 m deep: floor top y=-6.5). Cross quays (walkable, y=0) between them z 105..125, 215..235, 325..345, plus z 0..15 and 435..450 |
| 168..200 | east quay (4 cranes: base x 178.8..197.2, z=35/100/310/365, jib over the dique; lamps x=171, benches) |
| 198..266 | towers (real ~27.5 m squares, 100/131/148 m, box colliders; rows x=212 and x=252) + plaza with the icon tower (248,225), 25 m square, 218 m |
| 270..300 | **Costanera Sur** promenade (trees x=273 / 297, benches, lamps) |
| 300..545 | **Reserva Ecologica** (Terrain tile at x 300..600, collider, grass/dirt-path/sand layers, Vegetation layers), lagoon at (455,320) |
| 515..549 | beach sloping into the river; walkable limit x=549 |
| > 549 | Rio de la Plata: "Rio de la Plata - cercano" (500 x 900 m, grid 64) + "Rio de la Plata - lejano" (6 x 6 km, static, grid 24) at y=-1.0 for the endless-ocean look (UNVERIFIED on a device) |

## Landmarks and gameplay objects (exact names)
| Name | Position / notes |
|---|---|
| `Spawn jugador` | (97, 0.06, 222) - the player object `Jugador` (bundled Female_Body_Rigged character, Player component) starts here |
| `Ambiente (hora del dia)` | Environment: timeOfDay 18.5 (sunset start), dayLengthMinutes 48 (48 real minutes = 24 h, so the 14 h shift 08:00-22:00 is 28 real minutes), latitude -34.6, weather clear, lightning off |
| `Dique 1`..`Dique 4` | Water components (lake preset, small waves), surface y=-1.2, floor collider at y=-4; centre x=138 |
| `Laguna Reserva` | Water pond at (455,-0.6,320), 56 x 56 m rectangle over a terrain bowl (the land above the surface is transparent). 14 invisible blockers "Laguna - borde NN" fence the bank |
| `Puente de la Mujer - pivote` | empty at (126, 0, 170) = the model pivot. **Rotate THIS about Y** to swing the bridge (0 deg = closed). Children: the deck, the mast `arch_puente_mujer_mastil` (turn together, its cables end at the closed-deck anchors) and two parapets "Puente de la Mujer - baranda norte/sur" |
| `Puente de la Mujer - tablero` | child of the pivot, models scaled 0.6 (real deck 100 m -> 60 m, spans the dique x 108..168). Box collider top at y=0 flush with the quays. Open (90 deg) it lies N-S inside Dique 3 (z about 128..212) |
| `Puente - bloqueo apertura` | box collider 60 x 3 x 7 at (138, 1.5, 170), **invisible (visible=false => its collider is off) by default**. The ambient agent must show it (`setVisible(true)`) while the bridge is open; it blocks both approaches. Do not show it while the player stands on the deck |
| `Pasarela Dique 4 / 2 - cubierta` | footbridge decks (60 x 0.6 x 4.2, collider, top y=0) at z=60 / 243 with rails; the 30 m model is stretched x2. Dique 1 has no crossing |
| `Parapeto Dique N ...` | 1 m concrete parapets around every basin (collider); gaps only at the crossings |
| Museum ships | `arch_nave_fragata` at (153,-1.2,396.5) in Dique 1 (z 349.9..430.1), `arch_nave_corbeta` at (153,-1.2,287) in Dique 2 (z 254.8..316), origin at the waterline, yaw 90 (bow to the north); no collider. Delivery markers on the east quay (173, z) |
| `Trafico ruta A` / `Trafico ruta B` | closed loops on the avenue (A lanes x=29 south-bound / x=41 north-bound; B lanes x=25 / x=45). Children `... - p1..p6` |
| `Trafico vehiculo 01..06` | 4 cars + 2 buses (models or proxies) parked on the lanes, **no collider**, free to be moved by the ambient agent |
| `Peaton ruta 01..12` | closed pedestrian loops (see below). The parent is at the first point; children `Peaton ruta NN - p1..pK` hold the waypoints (use their WORLD positions; the last connects to the first). All verified walkable by the test (raycast every 2 m: no water, no building) |
| `Gaviota nido 01..08` | nests: 01-04 above galpon roofs (y=30), 05-06 above crane tops (y=27), 07-08 on the beach (x=543) |
| `Carrito 01..04` | choripan carts (model/proxy) next to the `Puesto choripan NN` markers (marker is 1.8 m west of the cart) |
| `Cartel - <restaurant>` | emissive orange sign above each restaurant marker |
| `Luz farol` | 14 warm point lights along the two promenades (night look) |
| `Taller - edificio` | solid 14 x 5 x 10 m building at (80,2.5,225); marker `Taller - Tienda de equipo` is in front (71, 225) |

### Pedestrian loops (corner points; the full list with y is in the tables)
01 Dique 4 ring (via Pasarela z=60) - 02 Dique 3 west/east quays (z 115..225) - 03 Dique 2 - 04 Dique 1 (south end z=442) - 05 / 06 avenue west sidewalk crossing the avenue at z=200 / 410 - 07 Costanera Sur (x 274..296) - 08 plaza around the icon tower (diamond r=28) - 09 reserve north loop - 10 lagoon rim (r=30) - 11 reserve south loop - 12 east quay (x 171..173).

## Assets
`placeMaderoModel(file,pos,yaw,scale)` uses `assets/models/madero/<file>` when present (copied to `Assets/Models/Madero/`, textures to `Assets/textures/madero/`), else a primitive named `PROXY <file>`. Real conventions (arch README): galpon origin = footprint centre, front +Z; ships origin at the waterline, bow +X; crane rails along X, jib +Z (placed yaw -90: rails along z, jib over the dique); bridge deck origin = pivot, mast origin = pivot; props/vehicles face +Z. Facades are zero-thickness, so galpones, towers and cranes get explicit BOX colliders (props none: Player.autoColliders in Play). `tests/madero_tests.cpp` logs the world bounds of every placed arch model and raycasts all markers and every pedestrian loop against them.

## Marker tables (generated from the built scene: `tools/madero/layout/gen_map_doc.sh`)
Figuritas and mates are small emissive objects (0.3 m) scattered deterministically (fixed seed) away from buildings, water and the avenue road; figuritas 01-04 hide in the alleys at x=80. Gaviota nidos are NOT at ground height.

### `Pedido - `

| Name | x | y | z |
|---|---|---|---|
| Pedido - Parrilla El Dique | 95.5 | 0.05 | 36.5 |
| Pedido - Pizzeria La Costanera | 95.5 | 0.05 | 79.5 |
| Pedido - Cafe del Puente | 95.5 | 0.05 | 146.5 |
| Pedido - Heladeria Mate y Luna | 95.5 | 0.05 | 189.5 |
| Pedido - Sushi Madero | 95.5 | 0.05 | 266.5 |
| Pedido - Panaderia Los Ladrillos | 95.5 | 0.05 | 306.5 |
| Pedido - Cantina Los Faroles | 95.5 | 0.05 | 372.0 |
| Pedido - Empanadas Del Muelle | 95.5 | 0.05 | 420.0 |
| Pedido - Bodegon La Grua | 284.0 | 0.05 | 100.0 |

### `Entrega - `

| Name | x | y | z |
|---|---|---|---|
| Entrega - Torre Aguamarina | 195.0 | 0.05 | 45.0 |
| Entrega - Torre Cristal | 195.0 | 0.05 | 115.0 |
| Entrega - Hotel Faro del Dique | 195.0 | 0.05 | 255.0 |
| Entrega - Torre Delta | 195.0 | 0.05 | 330.0 |
| Entrega - Torre Albatros | 195.0 | 0.05 | 418.0 |
| Entrega - Torre Horizonte | 235.0 | 0.05 | 70.0 |
| Entrega - Torre Faro | 235.0 | 0.05 | 150.0 |
| Entrega - Torre Mirador | 235.0 | 0.05 | 300.0 |
| Entrega - Oficinas Torre Puerto | 235.0 | 0.05 | 385.0 |
| Entrega - Torre Icono (lobby) | 248.0 | 0.05 | 203.0 |
| Entrega - Fragata Museo | 173.0 | 0.05 | 396.5 |
| Entrega - Corbeta Museo | 173.0 | 0.05 | 287.0 |
| Entrega - Kiosco de la Reserva | 330.0 | 0.05 | 232.0 |
| Entrega - Oficinas del Muelle | 95.5 | 0.05 | 22.0 |
| Entrega - Plaza de las Grullas | 248.0 | 0.05 | 182.0 |
| Entrega - Pasarela Sur | 101.0 | 0.05 | 285.0 |
| Entrega - Puente de la Mujer (mastil) | 103.0 | 0.05 | 178.0 |
| Entrega - Mirador de la Costanera | 296.0 | 0.05 | 60.0 |
| Entrega - Embarcadero Dique 2 | 176.0 | 0.05 | 300.0 |

### `Postal - `

| Name | x | y | z |
|---|---|---|---|
| Postal - Puente de la Mujer | 101.0 | 0.05 | 190.0 |
| Postal - Galpones al atardecer | 174.0 | 0.05 | 250.0 |
| Postal - Fragata Museo | 174.0 | 0.05 | 372.0 |
| Postal - Corbeta Museo | 174.0 | 0.05 | 262.0 |
| Postal - Torre Icono | 235.0 | 0.05 | 205.0 |
| Postal - Costanera Sur | 285.0 | 0.05 | 225.0 |
| Postal - Laguna de la Reserva | 455.0 | 0.05 | 288.0 |
| Postal - Rio de la Plata | 542.0 | -0.64 | 225.0 |
| Postal - Avenida Alicia Moreau de Justo | 52.0 | 0.05 | 300.0 |
| Postal - Grua Portuaria | 177.0 | 0.05 | 118.0 |
| Postal - Dique 4 norte | 138.0 | 0.05 | 7.0 |
| Postal - Mirador de la Reserva | 360.0 | 0.10 | 150.0 |

### `Figurita `

| Name | x | y | z |
|---|---|---|---|
| Figurita 01 | 80.0 | 0.50 | 59.0 |
| Figurita 02 | 80.0 | 0.50 | 171.0 |
| Figurita 03 | 80.0 | 0.50 | 242.0 |
| Figurita 04 | 80.0 | 0.50 | 399.0 |
| Figurita 05 | 14.4 | 0.50 | 439.3 |
| Figurita 06 | 17.1 | 0.50 | 79.1 |
| Figurita 07 | 14.6 | 0.50 | 275.6 |
| Figurita 08 | 100.5 | 0.50 | 279.0 |
| Figurita 09 | 92.1 | 0.50 | 333.7 |
| Figurita 10 | 96.2 | 0.50 | 238.9 |
| Figurita 11 | 182.1 | 0.50 | 210.7 |
| Figurita 12 | 170.4 | 0.50 | 36.8 |
| Figurita 13 | 176.0 | 0.50 | 387.7 |
| Figurita 14 | 191.9 | 0.50 | 256.1 |
| Figurita 15 | 189.9 | 0.50 | 281.9 |
| Figurita 16 | 216.6 | 0.50 | 224.2 |
| Figurita 17 | 262.2 | 0.50 | 235.3 |
| Figurita 18 | 219.6 | 0.50 | 188.9 |
| Figurita 19 | 276.1 | 0.50 | 15.4 |
| Figurita 20 | 296.7 | 0.50 | 142.9 |
| Figurita 21 | 294.0 | 0.50 | 231.1 |
| Figurita 22 | 272.7 | 0.50 | 397.6 |
| Figurita 23 | 414.0 | 0.50 | 285.0 |
| Figurita 24 | 364.8 | 0.50 | 404.5 |
| Figurita 25 | 329.0 | 0.50 | 363.6 |
| Figurita 26 | 359.4 | 0.50 | 204.4 |
| Figurita 27 | 326.0 | 0.50 | 412.8 |
| Figurita 28 | 322.4 | 0.50 | 105.3 |
| Figurita 29 | 346.4 | 0.51 | 299.7 |
| Figurita 30 | 515.2 | 0.50 | 175.9 |

### `Mate `

| Name | x | y | z |
|---|---|---|---|
| Mate 01 | 61.6 | 0.60 | 239.4 |
| Mate 02 | 63.4 | 0.60 | 371.3 |
| Mate 03 | 64.2 | 0.60 | 97.2 |
| Mate 04 | 93.7 | 0.60 | 169.1 |
| Mate 05 | 99.1 | 0.60 | 152.5 |
| Mate 06 | 96.6 | 0.60 | 140.1 |
| Mate 07 | 184.0 | 0.60 | 428.5 |
| Mate 08 | 185.2 | 0.60 | 248.4 |
| Mate 09 | 174.7 | 0.60 | 99.9 |
| Mate 10 | 210.3 | 0.60 | 192.8 |
| Mate 11 | 248.0 | 0.60 | 171.2 |
| Mate 12 | 237.1 | 0.60 | 201.9 |
| Mate 13 | 295.7 | 0.60 | 201.1 |
| Mate 14 | 293.6 | 0.60 | 276.7 |
| Mate 15 | 273.7 | 0.60 | 111.4 |
| Mate 16 | 465.1 | 0.60 | 214.3 |
| Mate 17 | 340.2 | 0.61 | 316.3 |
| Mate 18 | 332.0 | 0.60 | 148.7 |
| Mate 19 | 519.5 | 0.57 | 303.0 |
| Mate 20 | 427.0 | 0.60 | 333.8 |

### `Puesto choripan `

| Name | x | y | z |
|---|---|---|---|
| Puesto choripan 01 | 64.2 | 0.05 | 105.0 |
| Puesto choripan 02 | 178.2 | 0.05 | 200.0 |
| Puesto choripan 03 | 284.2 | 0.05 | 150.0 |
| Puesto choripan 04 | 316.2 | 0.05 | 205.0 |

### `Taller - `

| Name | x | y | z |
|---|---|---|---|
| Taller - edificio | 80.0 | 2.50 | 225.0 |
| Taller - Tienda de equipo | 71.0 | 0.05 | 225.0 |

### `Spawn jugador`

| Name | x | y | z |
|---|---|---|---|
| Spawn jugador | 97.0 | 0.06 | 222.0 |

### `Gaviota nido `

| Name | x | y | z |
|---|---|---|---|
| Gaviota nido 01 | 80.0 | 30.00 | 36.5 |
| Gaviota nido 02 | 80.0 | 30.00 | 146.5 |
| Gaviota nido 03 | 80.0 | 30.00 | 266.5 |
| Gaviota nido 04 | 80.0 | 30.00 | 372.0 |
| Gaviota nido 05 | 188.0 | 27.00 | 35.0 |
| Gaviota nido 06 | 188.0 | 27.00 | 365.0 |
| Gaviota nido 07 | 543.0 | -0.45 | 120.0 |
| Gaviota nido 08 | 543.0 | -0.45 | 330.0 |

### `Peaton ruta `

| Name | x | y | z |
|---|---|---|---|
| Peaton ruta 01 | 100.0 | 0.05 | 60.0 |
| Peaton ruta 01 - p1 | 100.0 | 0.05 | 60.0 |
| Peaton ruta 01 - p2 | 100.0 | 0.05 | 115.0 |
| Peaton ruta 01 - p3 | 176.0 | 0.05 | 115.0 |
| Peaton ruta 01 - p4 | 176.0 | 0.05 | 60.0 |
| Peaton ruta 02 | 100.0 | 0.05 | 115.0 |
| Peaton ruta 02 - p1 | 100.0 | 0.05 | 115.0 |
| Peaton ruta 02 - p2 | 100.0 | 0.05 | 225.0 |
| Peaton ruta 02 - p3 | 176.0 | 0.05 | 225.0 |
| Peaton ruta 02 - p4 | 176.0 | 0.05 | 115.0 |
| Peaton ruta 03 | 100.0 | 0.05 | 225.0 |
| Peaton ruta 03 - p1 | 100.0 | 0.05 | 225.0 |
| Peaton ruta 03 - p2 | 100.0 | 0.05 | 335.0 |
| Peaton ruta 03 - p3 | 176.0 | 0.05 | 335.0 |
| Peaton ruta 03 - p4 | 176.0 | 0.05 | 225.0 |
| Peaton ruta 04 | 100.0 | 0.05 | 335.0 |
| Peaton ruta 04 - p1 | 100.0 | 0.05 | 335.0 |
| Peaton ruta 04 - p2 | 100.0 | 0.05 | 442.0 |
| Peaton ruta 04 - p3 | 176.0 | 0.05 | 442.0 |
| Peaton ruta 04 - p4 | 176.0 | 0.05 | 335.0 |
| Peaton ruta 05 | 17.0 | 0.05 | 30.0 |
| Peaton ruta 05 - p1 | 17.0 | 0.05 | 30.0 |
| Peaton ruta 05 - p2 | 17.0 | 0.05 | 200.0 |
| Peaton ruta 05 - p3 | 55.0 | 0.05 | 200.0 |
| Peaton ruta 05 - p4 | 55.0 | 0.05 | 30.0 |
| Peaton ruta 06 | 17.0 | 0.05 | 240.0 |
| Peaton ruta 06 - p1 | 17.0 | 0.05 | 240.0 |
| Peaton ruta 06 - p2 | 17.0 | 0.05 | 410.0 |
| Peaton ruta 06 - p3 | 55.0 | 0.05 | 410.0 |
| Peaton ruta 06 - p4 | 55.0 | 0.05 | 240.0 |
| Peaton ruta 07 | 274.0 | 0.05 | 30.0 |
| Peaton ruta 07 - p1 | 274.0 | 0.05 | 30.0 |
| Peaton ruta 07 - p2 | 274.0 | 0.05 | 420.0 |
| Peaton ruta 07 - p3 | 296.0 | 0.05 | 420.0 |
| Peaton ruta 07 - p4 | 296.0 | 0.05 | 30.0 |
| Peaton ruta 08 | 220.0 | 0.05 | 225.0 |
| Peaton ruta 08 - p1 | 220.0 | 0.05 | 225.0 |
| Peaton ruta 08 - p2 | 248.0 | 0.05 | 197.0 |
| Peaton ruta 08 - p3 | 276.0 | 0.05 | 225.0 |
| Peaton ruta 08 - p4 | 248.0 | 0.05 | 253.0 |
| Peaton ruta 09 | 330.0 | 0.05 | 225.0 |
| Peaton ruta 09 - p1 | 330.0 | 0.05 | 225.0 |
| Peaton ruta 09 - p2 | 345.0 | 0.07 | 150.0 |
| Peaton ruta 09 - p3 | 400.0 | 0.05 | 100.0 |
| Peaton ruta 09 - p4 | 470.0 | 0.05 | 110.0 |
| Peaton ruta 09 - p5 | 520.0 | 0.03 | 150.0 |
| Peaton ruta 09 - p6 | 500.0 | 0.05 | 250.0 |
| Peaton ruta 09 - p7 | 430.0 | 0.05 | 235.0 |
| Peaton ruta 09 - p8 | 380.0 | 0.05 | 215.0 |
| Peaton ruta 10 | 455.0 | 0.05 | 350.0 |
| Peaton ruta 10 - p1 | 455.0 | 0.05 | 350.0 |
| Peaton ruta 10 - p2 | 475.0 | 0.03 | 340.0 |
| Peaton ruta 10 - p3 | 485.0 | 0.05 | 320.0 |
| Peaton ruta 10 - p4 | 475.0 | 0.03 | 300.0 |
| Peaton ruta 10 - p5 | 455.0 | 0.05 | 290.0 |
| Peaton ruta 10 - p6 | 435.0 | 0.03 | 300.0 |
| Peaton ruta 10 - p7 | 425.0 | 0.05 | 320.0 |
| Peaton ruta 10 - p8 | 435.0 | 0.03 | 340.0 |
| Peaton ruta 11 | 380.0 | 0.05 | 215.0 |
| Peaton ruta 11 - p1 | 380.0 | 0.05 | 215.0 |
| Peaton ruta 11 - p2 | 380.0 | 0.08 | 300.0 |
| Peaton ruta 11 - p3 | 420.0 | 0.05 | 360.0 |
| Peaton ruta 11 - p4 | 480.0 | 0.05 | 380.0 |
| Peaton ruta 11 - p5 | 520.0 | 0.01 | 330.0 |
| Peaton ruta 11 - p6 | 500.0 | 0.05 | 250.0 |
| Peaton ruta 11 - p7 | 430.0 | 0.05 | 235.0 |
| Peaton ruta 12 | 171.0 | 0.05 | 40.0 |
| Peaton ruta 12 - p1 | 171.0 | 0.05 | 40.0 |
| Peaton ruta 12 - p2 | 171.0 | 0.05 | 420.0 |
| Peaton ruta 12 - p3 | 173.0 | 0.05 | 420.0 |
| Peaton ruta 12 - p4 | 173.0 | 0.05 | 40.0 |

### `Trafico ruta `

| Name | x | y | z |
|---|---|---|---|
| Trafico ruta A | 29.0 | 0.05 | 10.0 |
| Trafico ruta A - p1 | 29.0 | 0.05 | 10.0 |
| Trafico ruta A - p2 | 29.0 | 0.05 | 225.0 |
| Trafico ruta A - p3 | 29.0 | 0.05 | 440.0 |
| Trafico ruta A - p4 | 41.0 | 0.05 | 440.0 |
| Trafico ruta A - p5 | 41.0 | 0.05 | 225.0 |
| Trafico ruta A - p6 | 41.0 | 0.05 | 10.0 |
| Trafico ruta B | 25.0 | 0.05 | 25.0 |
| Trafico ruta B - p1 | 25.0 | 0.05 | 25.0 |
| Trafico ruta B - p2 | 25.0 | 0.05 | 225.0 |
| Trafico ruta B - p3 | 25.0 | 0.05 | 425.0 |
| Trafico ruta B - p4 | 45.0 | 0.05 | 425.0 |
| Trafico ruta B - p5 | 45.0 | 0.05 | 225.0 |
| Trafico ruta B - p6 | 45.0 | 0.05 | 25.0 |

