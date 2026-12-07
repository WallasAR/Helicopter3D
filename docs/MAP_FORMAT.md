# Formato de mapa (schema_version 1)

Cada mapa é uma pasta `assets/maps/<id>/` carregada em tempo de execução (nada de mapa hardcoded):

| Arquivo | Conteúdo |
|---|---|
| `map.json` | Metadados, ambiente, entidades e objetivos (abaixo). |
| `height.png` | Relevo, **8 bits em escala de cinza** (modo L). Altura em metros = `pixel / 255 * height_scale`. Máx. 256x256. |
| `tiles.png` | Material por célula, **8 bits em escala de cinza**: o valor do pixel é o id do material (`terrain_materials` em `textures/world_atlas.json`). Mesmo tamanho do `height.png`. |
| `tiles_preview.png`, `preview.png` | Só para humanos (cores dos materiais; visão geral com entidades). O engine ignora. |

## Coordenadas
`x` = leste (m), `z` = sul (m), `y` = cima. Coluna da imagem = x, linha = z, 1 célula = `cell_m` metros. Nas posições `[x, z]` o `y` vem do terreno (+ `agl_m` quando existir, "acima do solo").

## Campos de `map.json`
| Campo | Tipo | Descrição |
|---|---|---|
| `schema_version` | int | Sempre 1 nesta versão. |
| `id`, `name` | string | Identificador (igual ao nome da pasta) e nome exibido. |
| `size_m` | [w, d] | Tamanho em metros; deve ser `largura_px * cell_m` x `altura_px * cell_m`. |
| `cell_m`, `height_scale` | número | Metros por célula; altura máxima (m) do pixel 255. |
| `water_level_m` | número | Plano d'água em metros. Água = terreno abaixo disso (materiais `water`/`water_deep`). |
| `heightmap`, `materials`, `terrain_atlas` | string | Nomes dos arquivos e do JSON do atlas. |
| `sky` | [cor, cor] | Degradê zênite → horizonte (`#rrggbb`). |
| `sun`, `light` | obj | Direção da luz (`dir`), `color`, `ambient`; `sun.sprite` é o sprite de `sprites/sky`. |
| `fog` | obj | `color`, `near`, `far` (m). |
| `clouds` | obj | `count`, `types` (sprites de `sky`), `altitude_m`, `wind` [x, z] m/s. |
| `ambient` | obj | `loop` (nome em `audio/sfx/sfx.json`) e `volume`. |
| `bounds` | obj | `soft_margin_m` (aviso/retorno perto da borda) e `max_altitude_m`. |
| `time_limit_s` | int | Tempo máximo da missão. |
| `spawn` | obj | `pos`, `yaw` (graus, 0 = norte, 90 = leste), `pad` (id do helipad inicial). |
| `helipads[]` | lista | `id`, `pos`, `radius_m`, `refuel`, `rearm`, `repair`. Terreno plano (variação ≤ 0,8 m no raio). |
| `props[]` | lista | `type` (nome em `sprites/props.json`), `pos`, `yaw`. O renderer pode usar billboard ou modelo 3D por tipo. |
| `enemies[]` | lista | `id` único, `type` (de `data/enemies.json`), `pos`, `patrol` (waypoints, opcional), `agl_m` (voadores). |
| `checkpoints[]` | lista | Anéis do time trial: `pos`, `agl_m`, `radius_m` (ordem = ordem de passagem). |
| `survivors[]` | lista | Posições `[x, z]` de resgate. |
| `objectives[]` | lista | Ver abaixo. |
| `medals` | obj | `gold` > `silver` > `bronze` > 0 (pontuação mínima). |

### Objetivos (`objectives[].type`)
| type | Campos | Conclui quando |
|---|---|---|
| `destroy` | `enemy_type`, `count` | destruir `count` inimigos desse tipo |
| `land` | `pad` | pousar suavemente no helipad (regra de pouso do plano) |
| `checkpoints` | `par_time_s` | atravessar todos os `checkpoints[]` em ordem |
| `rescue` | `count` | resgatar `count` sobreviventes |

Comuns: `id`, `required` (bool), `score`, `after` (lista de ids que precisam estar concluídos antes).

## Validação
`python3 tools/validate/validate_map.py assets/maps/<id> assets` confere esquema, tamanhos, ids de material, tipos de prop/inimigo, posições (limites, água, planicidade dos helipads), referências de objetivos e do áudio ambiente. Cada erro sai como `campo: mensagem` e o código de saída é 1 se houver erro. O carregador do jogo deve produzir mensagens equivalentes.

## Criar outro mapa
Copie `tools/assetgen/gen_map_teste01.py`, mude layout/seeds/materiais, gere e valide. Mapas procedurais por seed usam este mesmo formato.
