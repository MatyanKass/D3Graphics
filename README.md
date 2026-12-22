# D3Graphics

Light and rendering engine of the D3 family (with D3Sound, D3Physics): real-time and offline
rendering on one physical light model, from Mali phones to PC. Version 0.1, Vulkan 1.1,
Licence: Apache-2.0, see NOTICE. Used as the GPU renderer in [Kinex / D3 Engine](https://github.com/MatyanKass/D3Engine).

*Документация ниже на русском.*

Движок света и рендера семейства D3 (D3Sound, D3Physics, D3Graphics): реальное время и
офлайн-рендер на одной физике света, от телефона на Mali до ПК.

**Версия 0.1** — база реального времени на Vulkan 1.1:

- физическое небо: Рэлей, Ми, озон, многократное рассеяние (Hillaire 2020); положение
  Солнца по широте, дню года и времени; освещённость в люксах, проверена тестами против
  измеренных значений ясного неба;
- тени от Солнца с физической полутенью `w = d · 2·tan(угловой радиус Солнца)`;
- окно как площадной источник света (точная формула для многоугольника), отражённый свет
  по методу split-flux, SSAO для рассеянного света;
- PBR (GGX), стекло по точным формулам Френеля, автоэкспозиция в EV100, тонмаппинг AgX;
- показ: комната с мебелью, джойстик, множитель скорости, обзор пальцем, настройки (EN/RU).

Технический план и все решения: [docs/PLAN.md](docs/PLAN.md). Картинки: [docs/renders](docs/renders).

## Сборка

ПК (Linux/Windows, нужен Vulkan SDK или `glslang-tools` + `libvulkan-dev`, по желанию GLFW):

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
# optional: indirect light that follows the sun and the lamp, computed on the CPU by D3 Physics (no ray tracing)
#   cmake -S . -B build -DD3_FLUX_DIR=<folder of D3Physics>
./build/d3_tests                       # проверки физики неба и математики
./build/d3_showcase                    # окно: WASD, ПКМ — обзор, ЛКМ — интерфейс
./build/d3_showcase --headless out.png --time 14 --day 300   # кадр без окна
```

Android (arm64, Android 9+, Vulkan 1.1): `apps/showcase/android`, `./gradlew assembleRelease`.

## Лицензия

[Apache-2.0](LICENSE) — можно использовать и продавать, в том числе в коммерческих
продуктах, с указанием автора: файл [NOTICE](NOTICE) сохраняется в копиях и производных
работах. Сторонние компоненты: [THIRD_PARTY.md](THIRD_PARTY.md).
