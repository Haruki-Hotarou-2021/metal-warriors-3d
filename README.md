# Metal Warriors 3D (demo)
Demo 3D em terceira pessoa inspirada em Metal Warriors (SNES), feita em C + Raylib 5.5. Arte e modelos originais.

Fluxo: tela de titulo -> menu (One Player / Two Players / Versus / Options) -> selecao de mecha -> demo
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
