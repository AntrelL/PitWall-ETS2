<div align="center">

<img src="docs/images/logo.png" width="88" alt="">

# PitWall ETS2

**Пит-волл для гонок в Euro Truck Simulator 2**

Инженер видит пилота на живой карте со временем, секторами и телеметрией.<br>Пилот слышит инженера по рации.

<a href="https://github.com/AntrelL/PitWall-ETS2/releases/latest"><img src="https://img.shields.io/github/v/release/AntrelL/PitWall-ETS2?style=flat-square&color=5fb3ff&label=%D0%B2%D0%B5%D1%80%D1%81%D0%B8%D1%8F" alt="Последняя версия"></a>
<img src="https://img.shields.io/badge/Windows-10%20%7C%2011-2b343e?style=flat-square" alt="Windows 10, 11">
<img src="https://img.shields.io/badge/Linux-Proton%20%7C%20Wine-2b343e?style=flat-square" alt="Linux, Proton, Wine">
<img src="https://img.shields.io/badge/ETS2-1.62.4.2-2b343e?style=flat-square" alt="ETS2 1.62.4.2">
<a href="LICENSE"><img src="https://img.shields.io/badge/%D0%BB%D0%B8%D1%86%D0%B5%D0%BD%D0%B7%D0%B8%D1%8F-MIT-3ddc84?style=flat-square" alt="MIT"></a>

[English](README.md) · **Русский**

[Скачать](https://github.com/AntrelL/PitWall-ETS2/releases/latest) · [Быстрый старт](#быстрый-старт) · [Руководство](docs/ru/USER-GUIDE.md) · [Планы](docs/ROADMAP.md)

</div>

![Гонка: карта, время, секторы и телеметрия](docs/images/race.png)

> [!NOTE]
> Телеметрия, карта, деньги и уровень, команды мира проверены в самой игре 1.62.4.2 на Windows. Гонки, рация и Linux — пока только в демо-режиме и тестами. [Что осталось проверить](docs/ROADMAP.md#to-check-in-the-real-game-16242)

## Возможности

<table>
<tr>
<td width="50%" valign="top">
<a href="docs/images/telemetry.png"><img src="docs/images/telemetry.png" alt="Телеметрия"></a>
<h4>Телеметрия</h4>
Педали, обороты, перегрузка и скольжение каждого колеса на втором мониторе, круги по секторам.
</td>
<td width="50%" valign="top">
<a href="docs/images/replay.png"><img src="docs/images/replay.png" alt="Заезды и реплей"></a>
<h4>Заезды и реплей</h4>
Архив с реплеем. Два заезда рядом по дистанции показывают, где потеряно время. Выгрузка в CSV.
</td>
</tr>
<tr>
<td width="50%" valign="top">
<a href="docs/images/garage.png"><img src="docs/images/garage.png" alt="Гараж"></a>
<h4>Гараж</h4>
Находит машины в модах и меняет двигатель, коробку, шасси и физику. Настройка — отдельный мод, сама машина не меняется.
</td>
<td width="50%" valign="top">
<a href="docs/images/map.png"><img src="docs/images/map.png" alt="Карта"></a>
<h4>Карта</h4>
Дороги и города из файлов игры, метки питов и заправок, линейка и стрелка, которая ведёт пилота к любой точке.
</td>
</tr>
</table>

![Рация](docs/images/radio.png)

**Рация.** Связь по кнопке через рассчитанный FM-канал: шипение, ослабление вдали от питов, настоящий звук игры за голосом пилота. Частоты и каналы, кнопка на клавиатуре или руле, сигналы старта на слух.

![Две приборки: современная и классическая](docs/images/dashboard.png)

**Приборки.** Телефон или отдельное окно становится приборкой машины: достаточно отсканировать QR-код, ставить ничего не нужно. Два стиля, свои раскладки, а инженер может менять то, что видит пилот.

**Хронометраж.** Учитывается каждый кадр физики, линию пересекает передняя ось: погрешность расчёта меньше 0,01 мс при любой частоте кадров. Светофор, фальстарты, стартовая решётка, кольца и ралли из А в Б.

**Гонки.** Несколько пилотов на одной карте: один открывает гонку, остальные входят по приглашению. Общий старт по светофору, места и отрывы, итоги у каждого. У команд свои цвета и боксы; соперники видят только места и время.

**Два компьютера.** Инженер подключается к пилоту по IP с шифрованием, Windows и Linux в любом сочетании. Время считается у пилота, поэтому обрыв связи не портит заезд.

**А ещё.** Несколько окон под любые мониторы, сообщения поверх игры, время суток, погода и трафик, деньги и уровень, русский и английский языки, обновление одной кнопкой, демо-режим без игры.

## Как это устроено

![Плагин в игре передаёт каждый кадр в PitWall пилота, а он связан с PitWall инженера](docs/images/how.svg)

Можно и в одиночку: всё работает и на одном компьютере.

## Быстрый старт

1. Скачайте файл для своей системы из [последнего выпуска](https://github.com/AntrelL/PitWall-ETS2/releases/latest). Это один файл, ставить ничего не нужно.

   | Система | Файл | Что нужно |
   |---|---|---|
   | Windows 10, 11 | `PitWall-ETS2.exe` | Microsoft Edge |
   | Linux x86-64 | `PitWall-ETS2-linux` | Обычный браузер, игра в Proton или Wine. Сначала `chmod +x`. [Подробнее](docs/LINUX.md) |

2. Settings → Language → «Русский». Затем Настройки → папка игры → «Установить плагин».
3. Запустите игру, на вопрос о дополнениях SDK ответьте «ОК».
4. Трассы → «Новая» → «Записать проезд», проедьте трассу, затем «Разделить на секторы» и «Сохранить».
5. Гонка → выберите трассу → «Ждать старт».

> [!TIP]
> Посмотреть без игры: Настройки → «Включить демо». Windows может предупредить о неизвестном издателе: файл не подписан.

## Документация

На русском — [руководство](docs/ru/USER-GUIDE.md). Остальные документы на английском.

| Как пользоваться | Как сделано | Что дальше |
|---|---|---|
| [Руководство](docs/ru/USER-GUIDE.md) | [Устройство](docs/ARCHITECTURE.md) | [Планы](docs/ROADMAP.md) |
| [Два компьютера](docs/REMOTE.md) | [API](docs/API.md) | [Подробные планы](docs/PLANS.md) |
| [Linux](docs/LINUX.md) | [Форматы данных](docs/DATA-FORMATS.md) | [Первая проверка в игре](docs/GAME-CHECK.md) |
| [Рация](docs/RADIO.md) | [Плагин и SDK](docs/SCS-SDK.md) | [Steam](docs/STEAM.md) |
| [Гараж](docs/GARAGE.md) | [Разработка](docs/DEVELOPMENT.md) | [Настройка на ходу](docs/LIVE-TUNING.md) |
| [Правила хронометража](docs/RACE-RULES.md) | [Решения](docs/DECISIONS.md) | [История версий](CHANGELOG.md) |
| [Обновления](docs/UPDATES.md) | | |

Собрать самому: `build.bat` на Windows с Python 3, остальное скачается в папку проекта.

## Лицензия

[MIT](LICENSE). Сторонние части и их лицензии — в [thirdparty](thirdparty/README.md).
PitWall не связан с SCS Software. Euro Truck Simulator 2 — товарный знак SCS Software.
