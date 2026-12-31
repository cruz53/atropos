# Atropos Hardware File Specification

**Document status:** Working draft. The compiler checks it; nothing runs it yet.
**Specification version:** 0.2

## 1. Scope

This document defines the hardware file: which controller a project runs on, how it is
set up, what is connected to it, and which variable each input and output belongs to.

It fills in what `execution-model.md` §5, §6, and §13.4 leave to configuration.

## 2. The Idea

**A Program never mentions hardware.** It uses `StartPB`, not an address. The hardware
file says that `StartPB` is input 1.

* The same Program runs in the simulator, on an Arduino, and on a Linux PLC. Only the
  hardware file changes.
* All of the wiring is in one place, which can be read next to the electrical drawings.
* Moving a sensor to another input changes one line.

A project is a folder:

```text
Filler/
    atropos.project      Settings (project-settings.md)
    Filler.hardware      The controller, its network, its devices, and all I/O links
    Tank.atp             Programs
    Conveyor.atp
```

A hardware file refers to the Programs in its own folder. A folder may have more than one
hardware file, for example one for the simulator and one for the machine.

## 3. Example

```hardware
HARDWARE Filler : ARDUINO_OPTA

    TASK MainTask
        EVERY    := T#10ms;
        WATCHDOG := T#50ms;
        RUN Tank;
        RUN Conveyor;
    END_TASK

    ETHERNET Lan
        ADDRESS := '192.168.1.10';
        SUBNET  := '255.255.255.0';
    END_ETHERNET

    DEVICE Remote : MODBUS_TCP
        ADDRESS := '192.168.1.20';
        EVERY   := T#20ms;
        TIMEOUT := T#200ms;
        IN  ValveOpen : BOOL AT DISCRETE_INPUT 0;
        OUT Valve     : BOOL AT COIL 0;
        OUT Speed     : INT  AT HOLDING_REGISTER 4;
    END_DEVICE

    IO Tank
        StartPB   <- Local.I1;
        EStopOK   <- !Local.I2;
        Pressure  <- Local.I3 SCALE 0.0..10.0 TO 0.0..250.0;
        ValveOpen <- Remote.ValveOpen;
        RemoteOK  <- Remote.OK;
        FillValve -> Local.Q1;
        Drain     -> Remote.Valve;
        SpeedRef  -> Remote.Speed SCALE 0.0..60.0 TO 0..27648;
    END_IO

END_HARDWARE
```

Names, comments, numbers, and times are written as in Programs (`language.md` §3.4). Text
such as an address goes in single quotes.

## 4. Sections

Every section has a name, and names shall be unique in the file. An unknown setting is an
error, so that a spelling mistake cannot leave something unset without anyone noticing.

### 4.1 TASK

| Setting | Meaning |
|---|---|
| `EVERY` | How often the Programs run. Required. |
| `WATCHDOG` | Faults the controller if one run takes longer than this |
| `RUN Name;` | Runs this Program. They run in the order written. |

There shall be exactly one task for now. Several tasks raise questions about shared data
(`execution-model.md` §15) that are easier to answer once one works.

A Program that no task runs gets a warning.

### 4.2 ETHERNET

| Setting | Meaning |
|---|---|
| `ADDRESS`, `SUBNET` | A fixed address. Both are required, unless `DHCP` is used. |
| `GATEWAY` | Optional |
| `DHCP := TRUE` | Lets the network choose the address |

### 4.3 SERIAL

| Setting | Meaning |
|---|---|
| `BAUD` | Required |
| `PARITY` | `NONE`, `EVEN`, or `ODD` |
| `STOP_BITS` | 1 or 2 |

### 4.4 MODULE

An I/O module that is attached to the controller.

| Kind | Channels | Values |
|---|---|---|
| `DIGITAL_IN` | `Name.I1`, `Name.I2`, … | `BOOL` |
| `DIGITAL_OUT` | `Name.Q1`, … | `BOOL` |
| `DIGITAL_IO` | `Name.IO1`, …; each is an input or an output, by how it is linked | `BOOL` |
| `ANALOG_IN` | `Name.AI1`, … | `REAL`, in volts or milliamps |
| `ANALOG_OUT` | `Name.AQ1`, … | `REAL`, in volts or milliamps |
| `TEMPERATURE_IN` | `Name.AI1`, … | `REAL`, in degrees C |

`SLOT` is required, and so is `CHANNELS` unless the part is known. Slot 1 is next to the
controller, and channel 1 is the first on the module, whatever number is printed on it.

`PART` is the maker's part number:

```hardware
MODULE Buttons : DIGITAL_IN
    SLOT := 1;
    PART := 'UR20-16DI-P';
END_MODULE
```

If the compiler knows the part, it fills in `CHANNELS` and checks the kind of module. The
Weidmüller u-remote modules are known (§6.3). For any other part, the text is only a note.

Analog modules also need `RANGE`: `V_0_10`, `V_10_10` (-10 to 10 V), `MA_0_20`, or
`MA_4_20`. Temperature modules need `SENSOR`: `PT100`, `PT1000`, `NI100`, `NI1000`, or a
thermocouple from `TC_B`, `TC_E`, `TC_J`, `TC_K`, `TC_N`, `TC_R`, `TC_S`, and `TC_T`.
Whether a certain module takes that sensor is not checked.

### 4.5 DEVICE

Something that is reached over a network or a serial port, such as remote I/O, a drive, or
a meter.

| Setting | `MODBUS_TCP` | `MODBUS_RTU` |
|---|---|---|
| Where it is | `ADDRESS`, and `PORT` if it is not 502 | `PORT`, the name of a `SERIAL` section |
| `UNIT` | 0 to 255, usually left out | 1 to 247, required |
| `EVERY` | How often it is read and written. Required. | The same |
| `TIMEOUT` | How long without an answer means it is gone. Required. | The same |
| `WORD_ORDER` | `HIGH_FIRST` or `LOW_FIRST`, for values of two registers | The same |

`IN` and `OUT` lines give names to its data:

| Area | Direction | Types |
|---|---|---|
| `DISCRETE_INPUT` | `IN` | `BOOL` |
| `COIL` | `IN`, `OUT` | `BOOL` |
| `INPUT_REGISTER` | `IN` | `INT`, `UINT`; `DINT`, `UDINT`, and `REAL` take two registers |
| `HOLDING_REGISTER` | `IN`, `OUT` | The same |

**Addresses count from 0**, as they do on the wire. Many manuals count from 1 or write
40001 for the first holding register, which is `HOLDING_REGISTER 0` here.

Two outputs of a device shall not use the same address.

Other kinds of device will be added in the same form. IO-Link is one example: Atropos
would read an off-the-shelf IO-Link master, and a section would say what the bytes of each
sensor mean.

### 4.6 Status Bits

These can be linked to a `BOOL` like any input:

| Bit | TRUE when |
|---|---|
| `Device.OK` | The device has answered within its `TIMEOUT` |
| `Device.NO_REPLY` | It has not |
| `Device.REJECTED` | It answers, but refuses a request, for example for a wrong address |
| `Module.OK` | The module is present and matches this file |
| `Module.FAULT` | The module reports a problem |

### 4.7 Device Files

Makers publish files that describe their devices: EDS for EtherNet/IP and CANopen, ESI for
EtherCAT, GSDML for PROFINET, and IODD for IO-Link. Each one is about a device **on that
network**. It says how a master on the network talks to the device, so it helps only once
Atropos can be that master.

The plan is that the user takes the file from the maker and names it in the `DEVICE`, and
its channels then come from there. The project does not ship these files, because they
belong to the makers.

Modules that are attached to a controller do not need them. The controller's own software
already knows the modules, and `PART` tells Atropos about the channels.

## 5. I/O Links

`IO Tank` holds the links for the Program `Tank`. The arrow shows which way the value
goes: `<-` into the Program, `->` out to the hardware. `Local` is the controller itself.

* The variable shall be declared in the Program.
* One input channel may feed any number of variables. A variable shall have only one
  source.
* One output channel shall have exactly one variable.
* A variable that is fed from an input shall not be written by the Program.
* An output variable that the Program never writes gets a warning.
* `!` before a channel inverts a `BOOL`.
* A variable without a link is internal. That is not an error.

A terminal that can be both digital and analog is digital when it is linked to a `BOOL`,
and otherwise analog.

`SCALE a..b TO c..d` converts a number in a straight line. The first range is what goes
in, in the direction of the arrow, and the second is what comes out. Values beyond a range
are not limited. The result is rounded if it goes into a whole number, and stops at the end
of its type instead of wrapping. Without `SCALE`,
the types shall convert as in `type-system.md` §4.

### 5.1 When Values Move

On each run of a task, all inputs are read first, then the Programs run, and then all
outputs are written. An input therefore never changes in the middle of a scan.

A `DEVICE` is read and written at its own rate, in the background. The task uses the
newest values that have arrived and never waits for the network.

### 5.2 When Something Fails

| | Default | With `ELSE value` |
|---|---|---|
| Inputs of a device or module that fails | **Keep the last value** | Use this value instead |
| Outputs when the controller stops or faults | Turn off, or go to 0 | Use this value instead |

```hardware
IO Tank
    Level     <- Remote.Level ELSE 0;
    RemoteOK  <- Remote.OK;
    CoolingOn -> Local.Q2 ELSE TRUE;
END_IO
```

A kept value looks just like a good one, so a Program that depends on it should also check
the status bit.

What a remote station does with its outputs when it loses the network is set in the
station. Atropos cannot turn off an output that it cannot reach.

None of this is a safety function.

## 6. Controllers

| Name | Controller | I/O of its own |
|---|---|---|
| `SIMULATOR` | None. It is for a project without hardware; every other target can be simulated as well (`simulation.md`). | `I1`–`I32`, `Q1`–`Q32`, `AI1`–`AI8`, `AQ1`–`AQ8` |
| `ARDUINO_OPTA` | Arduino Opta | `I1`–`I8` (digital, or 0 to 10 V), relays `Q1`–`Q4` |
| `ARDUINO_UNO_Q` | Arduino UNO Q | `D0`–`D13`, `A0`–`A5`; 3.3 V pins; `LED3_R`, `LED3_G`, `LED3_B` on the board |
| `ARDUINO_VENTUNO_Q` | Arduino VENTUNO Q | `D0`–`D13`, `A0`–`A5`; 3.3 V pins; `LED3_R`, `LED3_G`, `LED3_B` on the board |
| `REVOLUTION_PI` | Revolution Pi | Modules |
| `WEIDMULLER_UC20` | Weidmüller u-control with u-OS | Modules |
| `WAGO_CC100` | WAGO Compact Controller 100 | `I1`–`I8`, `Q1`–`Q4`, `AI1`–`AI2`, `AQ1`–`AQ2`, `RTD1`–`RTD2`; no modules |
| `WAGO_PFC` | WAGO PFC | Modules |

The application writes a starting file for each of these. It runs every Program in the
folder and suggests a channel for each variable: those that the Program writes as outputs,
and the rest as inputs. **The suggestions are comments.** Nothing is connected until
someone has checked it and removed the `//`.

### 6.1 How Programs Reach Them

The compiler turns a project into C++ (`code-generation.md`). A small runtime for each
kind of controller adds the clock, the scan, and the I/O, and the open compiler for that
controller builds the result. One generator serves every target, so that they all behave
the same.

The simulator came first, because every other target can be compared with it. The Arduino
UNO Q is the first real controller. A Weidmüller u-control UC20-M4000 comes next.

### 6.2 Arduino UNO Q and VENTUNO Q

These have two processors: a large one with Linux, and a small one with Zephyr that
drives the pins ([1], [2]). The scan and the I/O belong on the small one, where nothing
in Linux can delay them. Linux can do the networking.

The pins are not PLC terminals. They work at 3.3 V, and two of them do not tolerate even
5 V ([3]). Field wiring needs interface modules.

### 6.3 Weidmüller

Every module in Weidmüller's own table of March 2025 ([6]) is known by its part number:

| Modules | Support |
|---|---|
| Digital inputs and outputs, relays, and the mixed digital module | `DIGITAL_IN`, `DIGITAL_OUT`, `DIGITAL_IO` |
| Analog inputs and outputs, including HART inputs as plain 4 to 20 mA | `ANALOG_IN`, `ANALOG_OUT` |
| Resistance thermometers and thermocouples | `TEMPERATURE_IN` |
| Counters, encoders, PWM, motors, strain gauges, power meters, serial ports, CAN, IO-Link | Not yet; the compiler says so |
| Safety modules | Refused. Atropos is not for safety functions. |
| Power feed and distribution | They have no signals, so they are not listed in the file |

None of this has run on a real rack yet. Whether a power feed module takes up a slot number
has to be checked there too.

An app can reach the I/O through the Data Hub, which has an event-based interface for
apps on the device and an HTTP interface that also works from outside ([4]). Before
relying on it, these need to be measured on a real unit:

* how much delay it adds, and how much that varies from scan to scan
* whether the newer real-time interface that Weidmüller mentions is open to anyone
* what happens to outputs if the Atropos app stops

## 7. Other Companies' Property

The project stays on the careful side. This is a policy, not legal advice.

* **Names:** use a product name only to say what Atropos works with. Make no claim of
  approval by a maker, and use no logos.
* **Interfaces:** use only what a maker publishes. Do not copy software or protocols, and
  do not take them apart.
* **Licenses:** record the license of everything that is used, before it is used.
* **Arduino:** use the open toolchain only, not the cloud services or the PLC IDE. Arduino
  says that the limits on reverse engineering in its newer terms cover only its cloud, and
  that what was open stays open ([5]).
* **Networks:** Modbus TCP and RTU come first because they are openly published. EtherNet/IP,
  PROFINET, EtherCAT, and IO-Link each belong to an organization with its own rules. Check
  those before adding one.

## 8. Draft Grammar

```ebnf
file      = "HARDWARE" ident ":" ident { section | io } "END_HARDWARE" ;
section   = keyword ident [ ":" ident ] { line } "END_" keyword ;
keyword   = "TASK" | "ETHERNET" | "SERIAL" | "MODULE" | "DEVICE" ;
            (* only MODULE and DEVICE have a kind after ":" *)
line      = setting | run | point ;
setting   = ident ":=" ( text | number | time | "TRUE" | "FALSE" | ident ) ";" ;
run       = "RUN" ident ";" ;                                       (* in TASK *)
point     = ( "IN" | "OUT" ) ident ":" ident "AT" ident number ";" ; (* in DEVICE *)
io        = "IO" ident { link } "END_IO" ;
link      = ident ( "<-" | "->" ) [ "!" ] ref [ scale ] [ "ELSE" constant ] ";" ;
scale     = "SCALE" number ".." number "TO" number ".." number ;
text      = "'" { character } "'" ;                                 (* on one line *)
```

## 9. Not Covered Yet

* Changing a program while it runs
* Retained values and where each controller stores them
* Variables shared between Programs
* Operator panels
* Motion, high-speed counters, and pulse outputs
* Setting up a controller for the first time, and protecting it on a network

## Sources

Read on 2026-12-30.

* [1] [Arduino UNO Q](https://docs.arduino.cc/hardware/uno-q/)
* [2] [Arduino VENTUNO Q](https://www.cnx-software.com/?p=167243)
* [3] [UNO Q pinout](https://docs.arduino.cc/resources/pinouts/ABX00162-full-pinout.pdf)
* [4] [Weidmüller Data Hub interfaces](https://support.weidmueller.com/online-documentation/latest/312416/en-GB/142279051.html)
* [5] [Arduino on its new terms](https://www.hackster.io/news/arduino-clarifies-terms-and-conditions-following-backlash-anything-that-was-open-stays-open-645e9ee9a51e)
* [6] [Weidmüller, which modules work with which couplers](https://assets.dam.weidmueller.com/assets/api/4cdbb16f-ad01-4cad-9aef-054439ea153c/Original/Combinability_of_UR20.pdf)
* [Arduino Opta datasheet](https://docs.rs-online.com/41f7/A700000016171928.pdf)
* [WAGO CC100 datasheet](https://www.wago.com/751-9301)
