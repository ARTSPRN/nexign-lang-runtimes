### Задача A. Внимание, чёрный ящик!

Пароль — `1923855305`. Сохранил его в `solution/password.txt`

#### Этап 1. Что за файл

```bash
cd labs/lab6
file artifacts/sus
strings artifacts/sus | grep -i password
readelf -Ws artifacts/sus | grep -E 'main$|puts@|scanf@'
```

> В архиве оказался исполняемый файл ELF64 для Linux x86-64, порядок байтов little-endian. Линковка динамическая, имена функций сохранились. В таблице символов нашёл `main` по адресу `0x400476`. Из функций libc для проверки интересны две. Через `puts` программа выводит сообщения, через `__isoc23_scanf` читает ввод

#### Этап 2. Ввод и проверка пароля

```bash
objdump -d -M intel --disassemble=main artifacts/sus
objdump -s -j .rodata artifacts/sus
```

После трёх вызовов `puts` в `main` нашёл такой участок

```asm
40049c:  lea    rax,[rbp-0x4]
4004a0:  mov    rsi,rax
4004a3:  mov    edi,0x401235
4004a8:  mov    eax,0x0
4004ad:  call   400380 <__isoc23_scanf@plt>
4004b2:  mov    eax,DWORD PTR [rbp-0x4]
4004b5:  cmp    eax,0x72abb3c9
4004ba:  jne    4004c8 <main+0x52>
```

> По адресу `0x401235` в `.rodata` лежат байты `25 64 0a 00`. Это строка `"%d\n"`. Получается, `scanf` читает одно десятичное число и записывает его по адресу `rbp-0x4`, который передали через `rsi`
>
> Из `[rbp-0x4]` в `eax` попадает уже 32-битное число. Команда `cmp` сравнивает его с `0x72abb3c9`. Если числа разные, `jne` переходит на `0x4004c8`, где для `puts` берётся строка `Wrong password, try agian!`. При равенстве перехода нет, следующая команда загружает адрес строки `Well done, you are a master hacker!`

Перевёл константу в десятичную систему

```bash
printf '%d\n' 0x72abb3c9
```

```text
1923855305
```

#### Этап 3. Проверка на оригинале

Запускал в Linux-ВМ на ARM64 через `qemu-x86_64` с glibc 2.41. На Linux x86-64 с glibc 2.38 или новее можно запускать `./artifacts/sus` напрямую

```bash
qemu-x86_64 ./artifacts/sus < solution/password.txt
```

```text
Welcome to your first test!
Please input the password:
WARNING: Please input password twice
Well done, you are a master hacker!
```

Программа просит ввести пароль дважды. Для проверки подал два числа и поменял их местами

```bash
printf '1923855305\n0\n' | qemu-x86_64 ./artifacts/sus | tail -1
printf '0\n1923855305\n' | qemu-x86_64 ./artifacts/sus | tail -1
```

```text
Well done, you are a master hacker!
Wrong password, try agian!
```

#### Вывод

Проверяется только первое число. Из-за `\n` в конце формата `scanf` после числа пропускает все пробельные символы и ждёт первый непробельный символ или конец ввода. Поэтому в терминале после Enter программа продолжает ждать, а при чтении из файла хватает одной строки с паролем
