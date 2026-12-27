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
python -I -B development/tools/package.py build out/VR-Havok-Exit-0.1.0-alpha.zip
```

В основную DLL при сборке включается SHA-256 второй DLL. Для проверки в игре используйте оба файла одного комплекта. Заголовки и библиотеки разработчиков HIGGS, PLANCK и VRIK для сборки не нужны.

## Проверка при завершении процесса

Тесты CTest запускают отдельный процесс с макетами объектов. Проверяются обычная выгрузка DLL, штатный выход с заданным ненулевым кодом, исходные и пустые массивы, неверные размерности и целостность файлов. Тесты Python отклоняют неполное подтверждение работы исправления.

Для реального прогона используйте [обёртку Skyrim Autotest](development/src/test/Invoke-ExitProbe.ps1) и [проверку результатов](development/src/test/verify_exit.py). Мод не зависит от этих инструментов. Игровой профиль и результаты испытаний не входят в дистрибутив.
