# VR Havok Exit

Самостоятельное дополнение к SKSE VR для проверки и устранения сбоя при выходе из Skyrim VR 1.4.15 с HIGGS 1.10.10 и PLANCK 0.8.3. Оригинальные сборки устанавливаются отдельно. Библиотеки модов и игровые ресурсы в репозиторий не входят.

[Установка и совместимость](development/docs/installation.ru.md) · [Причина сбоя и устройство плагина](development/docs/compatibility.md)

## Сборка

Понадобятся CMake 3.24 или новее, MSVC x64 с C++20, Windows 10 SDK, Ninja, Python 3.10 или новее и заголовки SKSE VR 2.0.12. Выполните команды в Developer PowerShell x64 из корня проекта. Укажите каталог `src`, содержащий `common` и `sksevr`, и свободный каталог сборки. Упаковщик отказывается перезаписывать существующий ZIP.

```powershell
cmake -S . -B build -G Ninja -DSKSE_SRC="D:/Skyrim Modding/Tools/SKSE VR Source/sksevr_2_00_12/src" -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build
ctest --test-dir build --output-on-failure
python -I -B development/src/test/test_evidence.py
python -I -B development/tools/package.py build out/VR-Havok-Exit-0.1.1-alpha.zip
```

В основную DLL при сборке включается SHA-256 второй DLL. Для проверки в игре используйте оба файла одного комплекта. Заголовки и библиотеки разработчиков HIGGS, PLANCK и VRIK для сборки не нужны.

## Проверка при завершении процесса

Тесты CTest запускают отдельный процесс с макетами объектов. Проверяются обычная выгрузка DLL, штатный выход с заданным ненулевым кодом, исходные и пустые массивы, неверные размерности и целостность файлов. Тесты Python отклоняют неполное подтверждение работы исправления.

Для реального прогона используйте [обёртку Skyrim Autotest](development/src/test/Invoke-ExitProbe.ps1) и [проверку результатов](development/src/test/verify_exit.py). Мод не зависит от этих инструментов. Игровой профиль и результаты испытаний не входят в дистрибутив.

Подготовьте собственный временный профиль Skyrim Autotest VR 0.5.1 с локальными сохранениями, конфигурацией DevBench 1.43.0 и виртуальными Vive. Включите Realm of Lorkhan, поддержку ESL и нужные ESP. Укажите оригиналы и обе DLL дополнения в `staged_plugins` и `vfs_pins` с полными хешами. Используйте отдельный runtime. Для основного контроля установите `vr_shutdown` равным `main-menu-v1`.

Для двухшаговой проверки используйте стандартный `vr-realm-smoke.json`. Для захвата флакона [генератор](development/src/test/grab_scenario.py) добавляет к нему семь действий по образцу контрольного сценария Skyrim Autotest. На входе в каталоге случая нужны `config.json` и `scenario.json`. Указанный ниже способ запуска предназначен для тестового стенда, использует штатную очередь и требует свободного имени каталога результатов.

```powershell
python -I -B development/src/test/grab_scenario.py $realmSmoke "$case/scenario.json"
& ./development/src/test/Invoke-ExitProbe.ps1 -Autotest "$runner/Autotest.cmd" -CaseDirectory $case -Profile $profile
python -I -B development/src/test/verify_exit.py $runner $case --suite stock --require-bits 7
```

Параметр `--suite` принимает `higgs` для одиночного HIGGS, `stock` для трёх модов с Nexus, `core` для VRIF и `full` для VRIF с обоими потребителями и наблюдателем HIGGS. Маска 1 требует обработки ссылки на мир, 5 добавляет массив PLANCK, 7 включает оба массива, 15 дополнительно требует непустого списка активных объектов PLANCK. Для отдельной проверки консольного выхода укажите `console-qqq-grace-v1` в конфигурации и в `--route`. Отдельный запуск напрямую через Autotest без общей диагностической секции проверяется с `--no-probe` вместо маски. Он подтверждает исход процесса без утверждений об отдельных полях.

Формат диагностической секции 2 содержит исходное число объектов и состояние отдельного владельца `g_currentlyDrivingRagdoll`. При наличии PLANCK проверка принимает только случай, в котором оба его указателя пусты. При выходе из активной ячейки сравнивайте PID, маски и точную ссылку захваченного предмета. Для проверки с переходом в меню список может оказаться уже пустым.

Перед удалением временных данных сверьте журнал SKSE, проверку файлов виртуальной Data, результаты сценария, код выхода, очередь и состояние сохранений. [Итоги испытаний](development/src/test/validation.ru.md) сохраняют краткую сводку.
