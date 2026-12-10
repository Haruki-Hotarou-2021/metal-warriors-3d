# Metal Warriors 3D (demo)
Demo 3D em terceira pessoa inspirada em Metal Warriors (SNES), feita em C + Raylib 5.5. Arte e modelos originais.

Fluxo: tela de titulo -> menu -> selecao de mecha -> demo (cenario claro com chao, alvos de treino, postos de abastecimento, tiro, sair/entrar do mecha).
(cenario em branco com chao, alvos de treino, tiro, Z-target e sistema de sair/entrar do mecha).

## Controles (layout SNES)
| SNES | Teclado / Mouse | Gamepad | Funcao |
|---|---|---|---|
| D-pad | WASD / setas | D-pad / analogico | mover |
| Y | J / clique esquerdo | X (esquerda) | tiro principal |
| B | K / Espaco | A (baixo) | pular / segurar = jetpack |
| X | U | Y (cima) | tiro secundario |
| A | I / E | B (direita) | sair do mecha / entrar no mecha |
| L | Q / Shift / clique direito | LB / LT | Z-target (segurar; sem alvo recentraliza a camera) |
| R | R / Tab | RB / RT | trocar de alvo |
| Start / Select | Enter / Esc, Backspace | Start / Back | menu |

No Android os controles aparecem na tela (L alterna o Z-target). O jogo roda sempre em tela cheia e a interface escala com o tamanho da tela.

## Build
`./build.sh linux` ou `./build.sh web`. O CI (.github/workflows/build.yml) compila Linux, Windows, Web (+GitHub Pages) e Android (APK debug) a cada commit.

## Escala (1 unidade = 1 m)
Piloto 1,92 m | Nitro 5,0 m | Havoc 4,7 m | Prometheus 5,8 m | demais mechas 3,5 m (provisorio, ate haver os modelos dos mechas).
O modelo do piloto (assets/pilot.mwm + pilot_albedo.jpg) foi convertido do mecha_pilot.glb (malha reduzida, textura reassada, pesos de articulacao). A animacao e procedural (shader de skinning na GPU).

## Controles atualizados
D-pad cima/baixo = mira a arma | D-pad esquerda/direita = troca municao secundaria | Y tiro | B pulo/jetpack (segurar) | X tiro secundario | A sair/entrar no mecha | L/R giram a camera | movimento: WASD / analogico esquerdo / joystick virtual.
