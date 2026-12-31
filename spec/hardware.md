# Atropos Hardware and I/O Specification

**Document status:** First draft for review. Nothing here is implemented.
**Specification version:** 0.1

## 1. Scope

This document proposes how a project describes its controller: which hardware it is, which
Programs run and how often, what is connected, and which variable each input and output
belongs to. Section 9 lists the decisions to make.

It fills in what `execution-model.md` §5, §6, and §13.4 leave to configuration.

## 2. The Idea

**A Program never mentions hardware.** It uses `StartPB`, not an address. One separate
file, the controller file, says that `StartPB` is input 1.

* The same Program runs in the simulator, on an Arduino, and on a Linux PLC. Only the
  controller file changes.
* All of the wiring is in one place, which can be read next to the electrical drawings.
* Moving a sensor to another input changes one line.

A project is a folder:

```text
Filler/
    atropos.project      Settings (project-settings.md)
    Filler.atc           The controller file: hardware, tasks, and I/O
    Tank.atp             Programs
    Conveyor.atp
```

## 3. Example

```text
CONTROLLER Filler : ARDUINO_OPTA

    TASK Fast EVERY T#10ms WATCHDOG T#50ms
        RUN Tank;
        RUN Conveyor;
    END_TASK

    // A remote I/O station with an IO-Link master in it.
    DEVICE Remote : MODBUS_TCP
        ADDRESS 192.168.1.20;
        EVERY   T#20ms;
        TIMEOUT T#200ms;
        IN  ValveOpen   : BOOL AT DISCRETE_INPUT 0;
        OUT ValveOutput : BOOL AT COIL 0;
        IN  LevelData   : IO_LINK AT INPUT_REGISTER 10 LENGTH 4;
    END_DEVICE

    // What the four bytes from the level sensor mean.
    DEVICE LevelSensor : IO_LINK ON Remote.LevelData
        IN  Distance : INT  AT BITS 16..31;
        IN  Switch1  : BOOL AT BIT 0;
    END_DEVICE

    IO Tank
        StartPB   <- Local.I1;
        EStopOK   <- Local.I2;
        Pressure  <- Local.I3 SCALE 0.0..10.0 TO 0.0..250.0;
        TankLevel <- LevelSensor.Distance;
        RemoteOK  <- Remote.OK;
        FillValve -> Local.Q1;
        Drain     -> Remote.ValveOutput;
    END_IO

END_CONTROLLER
```

## 4. Controller and Tasks

`CONTROLLER name : type` names the hardware. Each type has a description that ships with
Atropos and lists the channels built into it, which are read through `Local`.

A `TASK` runs Programs in the order written:

| Part | Meaning |
|---|---|
| `EVERY T#10ms` | How often the task runs |
| `EVERY SCAN` | Runs again as soon as it finishes |
| `WATCHDOG T#50ms` | Faults the controller if one run takes longer |
| `RUN Tank;` | Runs this Program |

The first version has **one task**. Several tasks raise questions about shared data
(`execution-model.md` §15) that are easier to answer once one works.

A Program shall be run by exactly one task. One that no task runs gets a warning.

## 5. Assigning I/O

`IO Tank` holds the assignments for the Program `Tank`. The arrow shows which way the
value goes: `<-` into the Program, `->` out to the hardware.

* The variable shall be declared in the Program. The types shall convert as in
  `type-system.md` §4.
* One input channel may feed any number of variables.
* One output channel shall have exactly one source.
* A variable that is fed from an input shall not be written by the Program.
* `!` before a channel inverts a `BOOL`: `EStopOK <- !Local.I2;`
* `SCALE low..high TO low..high` converts a number in a straight line.
* A variable with no assignment is internal. That is not an error.

### 5.1 When Values Move

On each run of a task, all inputs are read first, then the Programs run, and then all
outputs are written. An input therefore never changes in the middle of a scan.

A `DEVICE` on a network is read and written at its own rate, in the background. The task
uses the newest values that have arrived and never waits for the network.

### 5.2 When Something Fails

Each device has `OK : BOOL`. It turns FALSE when the device has not answered for its
`TIMEOUT`.

| | Default | Alternative |
|---|---|---|
| Inputs of a failed device | Keep the last value | `ELSE value` uses that value instead |
| Outputs when the controller stops or faults | Turn off, or go to 0 | `ELSE value` uses that value instead |

```text
TankLevel <- LevelSensor.Distance ELSE 0;
```

What a remote station does with its outputs when it loses the network is set in the
station. Atropos cannot turn off an output that it cannot reach.

None of this is a safety function.

## 6. IO-Link

IO-Link connects one smart sensor or actuator to one port of an **IO-Link master**. The
master collects the data and passes it on over an ordinary network.

**Atropos reads the master. It does not contain one.** A master needs special port
hardware and exact timing, and the software for it is sold under commercial licenses
(section 8). Any master with a Modbus TCP connection can be used from the start.

An IO-Link device sends a few bytes in a layout that its maker defines. `DEVICE … :
IO_LINK` gives names and types to the parts of it, so that the Program sees
`LevelSensor.Distance` and never a bit number.

Makers publish that layout in a file called an IODD. Later, the application should read
the IODD and write the `DEVICE` for you. The first version is typed by hand from the
data sheet.

Changing settings inside a sensor over IO-Link is not in the first version. Use the
master's own tool.

## 7. Controllers

### 7.1 How Programs Reach Them

The compiler turns a project into C++. A small runtime for each kind of controller adds
the clock, the scan, and the I/O. The compiler for that controller builds the result.

* One generator serves every target, so they all behave the same.
* Arduino, Zephyr, and Linux all have open C++ compilers.
* The generated code can be read, which helps to earn trust in it.

### 7.2 Order

| | Target | Why | Watch out for |
|---|---|---|---|
| 1 | **Simulator**, inside the application | No hardware needed, and every later target is compared with it | |
| 2 | **Arduino Opta** | A real DIN-rail PLC with 24 V I/O and an open C++ toolchain | Its software base is changing from Mbed to Zephyr ([1]). Build on Zephyr. |
| 3 | **Revolution Pi** | Open Debian Linux with root access and a documented process image ([2]) | Slower: its maker states cycles down to 5 ms |
| 4 | **Weidmüller u-control** with u-OS | Runs custom apps in containers, with published interfaces to its I/O ([3], [4]) | See 7.3 |
| 5 | **WAGO CC100 and PFC** | Linux, with a public firmware kit ([5]) | |

Small boards such as the Uno have very little memory and no industrial I/O. They should
work for learning, but are not a target to design for.

Any of these can also use Modbus TCP devices, so the choice of controller does not limit
the choice of I/O.

### 7.3 Weidmüller Notes

An app can reach the I/O through the Data Hub, which has an event-based interface for
apps on the device and an HTTP interface that also works from outside ([4]). Before
relying on it, these need to be tested on a real unit:

* how much delay it adds, and how much that varies from scan to scan
* whether the newer real-time interface that Weidmüller mentions is open to anyone
* what happens to outputs if the Atropos app stops

## 8. Licenses and Trademarks

This is a list of things to check, not legal advice.

* **Use product names only to say what works with what**, and make no claim of approval by
  a maker.
* **Use public interfaces and toolchains only.** Do not copy a maker's software or protocol
  by taking it apart.
* **Arduino** changed its terms after Qualcomm announced that it would buy the company.
  Arduino says that the limits on reverse engineering cover only its cloud services, and
  that what was open stays open ([6]). Atropos would use the open toolchain and neither the
  cloud nor the PLC IDE.
* **IO-Link** master software: the best known one is offered under GPL for evaluation, and
  under a paid license for products ([7]). Reading a finished master avoids the question.
* **Fieldbuses:** start with Modbus TCP, which is openly published. EtherNet/IP, PROFINET,
  and EtherCAT each belong to an organization with its own rules. Check those before
  adding one.
* **The Atropos license.** The runtime becomes part of every machine program. Atropos is
  under GPL 3, which could then reach the user's own program. `README.md` promises that it
  will not. The runtime needs a different license or a written exception **before the
  first program ships to a controller**.

## 9. Decisions to Review

1. **I/O outside the Program (§2).** Draft: always, in one controller file. The
   alternative is the IEC form, `StartPB AT %IX0.0 : BOOL;`, inside the Program.
2. **Failed inputs keep their last value (§5.2).** Draft: yes, with `OK` to check.
   The alternative is to go to 0, which is safer for some signals and worse for others.
3. **Outputs turn off when the controller stops (§5.2).** Draft: yes, unless `ELSE` says
   otherwise.
4. **One task at first (§4).**
5. **IO-Link through an external master (§6).**
6. **Generate C++ (§7.1).** The alternatives are an interpreter, which is simpler to
   change online but slower, and machine code, which is much more work.
7. **Order of targets (§7.2).**

## 10. Not Covered Yet

* Changing a program while it runs
* Retained values and where each controller stores them
* Variables shared between Programs
* Operator panels
* Motion, high-speed counters, and pulse outputs
* Setting up a controller for the first time, and protecting it on a network

## Sources

Read on 2026-12-30.

* [1] [Arduino's Zephyr cores leave beta](https://www.hackster.io/news/arduino-s-zephyr-rtos-based-cores-exit-beta-with-legacy-mbed-cores-to-be-deprecated-56ec71ef1f7f)
* [2] [Revolution Pi software](https://revolutionpi.com/en/software)
* [3] [Weidmüller u-OS](https://www.weidmuller.com/u-OS)
* [4] [Weidmüller Data Hub interfaces](https://support.weidmueller.com/online-documentation/latest/312416/en-GB/142279051.html)
* [5] [WAGO CC100 firmware kit](https://www.github.com/WAGO/cc100-firmware-sdk)
* [6] [Arduino on its new terms](https://www.hackster.io/news/arduino-clarifies-terms-and-conditions-following-backlash-anything-that-was-open-stays-open-645e9ee9a51e)
* [7] [RT-Labs I-Link](https://rt-labs.com/product/i-link/)
