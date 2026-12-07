# Assets do Helicopter3D Remaster (pixel art procedural)

Gerados por `tools/gen_assets.py` (determinístico, seed fixa). Nenhuma arte de terceiros.
Paleta travada de 32 cores em `data/palette.json` (todo pixel opaco usa essas cores; alfa é livre).

Regerar: `python3 tools/assetgen/gen_assets.py assets docs/previews/preview.png` (requer Pillow e numpy).

## Regras de uso no engine
- Filtro **GL_NEAREST** em tudo, **sem mipmaps**. Tiles do mundo: wrap REPEAT na malha (ou sampling por tile no atlas, com UV inset de 0.5 texel).
- Resolução interna do jogo: 320x180, escala inteira.
- Texturas RGBA; sprites com alfa parcial (fumaça, explosão, sombra, radar) usam blend alpha; explosão/muzzle ficam bons com blend aditivo.
- Cada arquivo `.json` ao lado do `.png` traz retângulos (x, y, w, h) em pixels; não hardcode coordenadas.

## Arquivos
| Arquivo | Conteúdo |
|---|---|
| `textures/world_atlas.png/.json` | 28 tiles 32x32 (8 colunas): terrenos, água, concreto, asfalto, helipad, listras de perigo, tijolo, madeira, metal, ferrugem, telhado, folhas, casca, caixa. `terrain_materials` no JSON mapeia o índice de material (valor do pixel em `tiles.png`) para o nome do tile. |
| `textures/vehicle_atlas.png/.json` | 16 tiles 32x32 (4 colunas): 5 skins do helicóptero (`skin_green`, `skin_desert`, `skin_urban`, `skin_rescue`, `skin_blackops`), vidro, metais, pá do rotor, borracha, luzes, 3 texturas de inimigos. Mapear cada grupo de primitivas do modelo a um tile; a skin troca só o tile do corpo. |
| `sprites/props.png/.json` | Billboards: pinheiro, árvore, palmeira, arbusto, pedra, cacto, caixa, barril, casa, torre. Âncora: base-centro. |
| `sprites/particles.png/.json` | Animações (`animations` no JSON, com fps): fumaça (8), explosão (8), muzzle flash (3), poeira (4); mais traçante, faíscas e `blob_shadow`. |
| `sprites/sky.png/.json` | Nuvens (3), sol, lua. |
| `ui/hud/hud.png/.json` | Mira, reticle de lock-on (buscando/travado), moldura e preenchimentos de barras (combustível, vida, perigo, munição), ícones (combustível, munição, míssil, vida, estrela, alvo, helipad, inimigo), medalhas bronze/prata/ouro, setas de objetivo, blips de radar, moldura do radar, painel 9-slice (`nine_slice`: 6) e botões (`nine_slice`: 5). |
| `ui/hud/compass.png/.json` | Faixa 360x14 (1 px = 1°, N em x=0), wrap horizontal; mostre uma janela de ~120 px centrada no rumo. |
| `fonts/font.png/.json` | Fonte bitmap 5x7 em células 6x10, branca (tinte no shader). ASCII 32..127: célula = cp-32; Latin-1 160..255: célula = (cp-160)+96. Minúsculas aparecem como maiúsculas; acentos pt-BR (Á À Â Ã É Ê Í Ó Ô Õ Ú Ç) incluídos. |
| `ui/hud/damage_vignette.png` | Overlay 320x180 de dano (bordas vermelhas com dither). |
| `ui/hud/touch.png/.json` | Base e knob de joystick virtual, botão redondo (normal/pressionado). |
| `ui/menu/heli_skins.png/.json` | Miniaturas laterais das 5 skins para o menu. |
| `ui/menu/logo.png` | Logo "HELICOPTER3D" em pixel art. |

| `audio/sfx/*.wav` + `audio/sfx/sfx.json` | 42 efeitos sonoros (WAV mono 16-bit 44,1 kHz, ~2,9 MB): motor/rotor/vento (loops), partida e desligamento, tiros, míssil, explosões, impactos, alertas, pickups, jingles e UI. O `sfx.json` traz categoria, loop, duração, volume padrão, `pitch_range`, `usage` e `groups` (variantes `mg_shot_1..3`, `hit_metal_1..3`). |
| `data/enemies.json` | Tipos de inimigo (`turret`, `aa_tank`, `drone`) com valores iniciais de tuning. |
| `maps/teste_01/` | Primeiro mapa de teste (ver `docs/MAP_FORMAT.md`): 256x256 m com base, estrada, lago com ilha, deserto, montanha nevada, mesa com helipad, 11 inimigos, 316 props, 7 anéis, 3 sobreviventes e 4 objetivos. Rode `python3 tools/validate/validate_map.py assets/maps/teste_01 assets`. |

## Áudio: como usar
- **Motor em camadas**: `turbine_loop` com `rate = 0.7 + 0.8*acelerador`; `rotor_chop_loop` com rate ligado à RPM do rotor; `wind_loop` com volume proporcional à velocidade. `engine_start`/`engine_stop` fazem a transição (crossfade com os loops).
- **Variações**: para grupos (`mg_shot`, `hit_metal`) sorteie a variante e aplique um pitch dentro de `pitch_range`.
- **Loops são cíclicos** (sem clique na emenda). One-shots começam e terminam em silêncio.
- Peso: ~2,9 MB em WAV. Para o orçamento web, converta no build para OGG ou reduza a taxa (22,05 kHz) nos efeitos agudos/UI.
- Aviso honesto: eu não consigo **ouvir** os sons. Verifiquei picos, DC, emendas dos loops, bordas e formas de onda/espectrogramas (`docs/previews/sfx_preview.png`). O acabamento de timbre e de mixagem precisa de ouvido humano; os parâmetros estão no topo de cada função de `tools/assetgen/gen_sfx.py`.

## Regerar
`python3 tools/assetgen/gen_assets.py assets docs/previews/preview.png` (imagens), `python3 tools/assetgen/gen_sfx.py assets/audio/sfx docs/previews/sfx_preview.png` (áudio), `python3 tools/assetgen/gen_map_teste01.py assets` (mapa).

## Limitações conhecidas (honestidade)
- É arte procedural de qualidade de protótipo: consistente e funcional, mas sem a personalidade de pixel art feita à mão. Dá para refinar no Aseprite mantendo a paleta e os nomes/retângulos dos JSON.
- Não incluídos: música, modelos 3D (malhas do helicóptero, inimigos e props; as texturas do atlas foram feitas para mapear nelas) e mais mapas.
