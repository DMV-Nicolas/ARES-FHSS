# How to Compile and Upload Code to an ESP32

This guide explains how to compile programs, save compiled firmware, upload it to an ESP32, and monitor serial output using `arduino-cli` on Linux.

## 1. Compile the program

To compile the program without specifying an output directory, execute:

```bash
arduino-cli compile --fqbn esp32:esp32:esp32 .
```

If you want to save the compiled files in a specific directory (`build/`), use:

```bash
arduino-cli compile --fqbn esp32:esp32:esp32 --output-dir ./build .
```

This generates the compiled firmware (`.bin`) and other necessary files inside the `build/` directory.

## 2. Upload the program to the ESP32

First, identify the ESP32 serial port by executing:

```bash
arduino-cli board list
```

For example, if the ESP32 appears as `/dev/ttyUSB0`, you can upload your program using one of the following methods.

### Upload directly from the source code

To compile and upload the program directly from the project directory, execute:

```bash
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 .
```

### Upload a previously compiled program

If you have already compiled and saved the firmware inside `build/`, you can upload it without compiling again:

```bash
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 --input-dir ./build
```

This allows you to upload a previously compiled version even if you have subsequently modified the source code.

## 3. Serial Monitor

To view messages sent by the ESP32 through the serial interface, execute:

```bash
arduino-cli monitor -p /dev/ttyUSB0 -c baudrate=115200
```

Make sure the baud rate matches the value configured in your program using `Serial.begin()`.

To exit the serial monitor, press `Ctrl + C`.

## 4. Command Parameters Reference

This section explains the parameters and arguments used in the commands throughout this guide.

### Compile commands

| Parameter           | Description                                                                    |
| ------------------- | ------------------------------------------------------------------------------ |
| `arduino-cli`       | Runs the Arduino command-line interface.                                       |
| `compile`           | Compiles the source code into firmware.                                        |
| `--fqbn`            | Specifies the Fully Qualified Board Name (FQBN), identifying the target board. |
| `esp32:esp32:esp32` | Identifies the ESP32 Dev Module.                                               |
| `--output-dir`      | Specifies the directory where compiled files will be stored.                   |
| `./build`           | Output directory, relative to the current working directory.                   |
| `.`                 | Specifies the current directory as the sketch location.                        |

### Board detection command

| Parameter | Description                                      |
| --------- | ------------------------------------------------ |
| `board`   | Accesses board-related commands.                 |
| `list`    | Lists connected boards and their detected ports. |

### Upload commands

| Parameter           | Description                                                        |
| ------------------- | ------------------------------------------------------------------ |
| `upload`            | Uploads compiled firmware to the board.                            |
| `-p`                | Specifies the serial port used to communicate with the board.      |
| `/dev/ttyUSB0`      | Example serial port assigned to the ESP32.                         |
| `--fqbn`            | Specifies the target board configuration.                          |
| `esp32:esp32:esp32` | Identifies the ESP32 Dev Module.                                   |
| `--input-dir`       | Specifies the directory containing previously compiled files.      |
| `./build`           | Directory containing the firmware and other compilation artifacts. |
| `.`                 | Specifies the sketch directory when uploading from source code.    |

### Serial monitor command

| Parameter         | Description                                         |
| ----------------- | --------------------------------------------------- |
| `monitor`         | Opens the serial monitor.                           |
| `-p`              | Specifies the serial port.                          |
| `/dev/ttyUSB0`    | Serial port assigned to the ESP32.                  |
| `-c`              | Specifies serial monitor configuration options.     |
| `baudrate=115200` | Sets the serial communication speed to 115200 baud. |
