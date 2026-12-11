# nPM1100 — Product Specification

> 本文档由数据手册 PDF 转换生成；纯文本版（已移除图片），正文与表格按原文保留。

## nPM1100 — Product Specification (v1.1)

nPM1100 is an integrated Power Management IC (PMIC) with a linear-mode lithium-ion/lithium-polymer
battery charger in a compact 2.1x2.1 mm WLCSP package. It has a highly efficient DC/DC buck regulator
with configurable dual mode output.
nPM1100 is an extremely compact PMIC device, created for space constrained applications that have
a small lithium-ion or lithium-polymer battery. It is compatible with all nRF52 and nRF53 Series SoCs,
supports charging batteries at up to 400 mA through USB, and delivers up to 150 mA of current to power
external components with regulated voltage.
A minimum of five passive components are required for operation. It is the perfect companion for nRF52
and nRF53 multiprotocol SoCs in battery powered designs and the device functions without a control
interface. Low quiescent current (IQ) extends battery life for shipping and storage with Ship mode, or in
operation using auto-controlled hysteretic buck mode for high efficiency down to 1 µA loads. Charge and
error indication LED drivers are built in. Charge profile limits are configurable and VBUS current limits can
be fixed or auto-controlled with on-chip USB port detection.
•
Ultra-high efficiency prolongs battery life or allows for use of smaller and less costly batteries
•
Small solution size leaves space for additional features without increasing product size
•
No software control
•
Automatic USB port detection minimizes development time

## Feature list

Features:
•
400 mA linear battery charger
•
1.8 V to 3.0 V, 150 mA step-down buck regulator
•
Linear charger for lithium-ion/lithium-polymer batteries
•
Step-down buck regulator with up to 92% efficiency
•
Adjustable charge current from 20 mA to 400 mA
•
Automatic transition between hysteretic and pulse width
modulation (PWM) modes
•
Selectable termination voltage of 4.1 V or 4.2 V
•
Forced PWM mode for clean power operation
•
Automatic trickle, constant current, and constant voltage charging
•
Pin-selectable output voltage (1.8 V, 2.1 V, 2.7 V, 3.0 V)
•
Battery thermal protection
•
Soft start-up
•
Discharge current limitation
•
LED drivers for charger state indication
•
JEITA compliant
•
Li-ion/Li-polymer USB battery charger with a high efficiency buck regulator
•
5 mA low side LED driver for charging indication
•
800 nA - Typical quiescent current
•
5 mA low side LED driver for error indication
•
460 nA - Shipping mode quiescent current
•
2.3 V to 4.35 V battery operating input range
•
Thermal protection
•
2.1x2.1 mm WLCSP package
•
Input regulator
•
Suitable for two layer PCB design
•
USB compatible current limit of 100 mA and 500 mA
•
4.1 V to 6.7 V input voltage range for normal operation
•
20 V overvoltage protection
•
Reverse current protection
•
3.0 V to 5.5 V system voltage output
•
USB port detection supporting the following types:
•
SDP
•
CDP/DCP
Applications:
•
Advanced wearables
•
Interactive entertainment devices
•
Health/fitness sensor and monitor devices
•
Remote controls
•
Advanced computer peripherals and I/O devices
•
Gaming controllers
•
Mouse
•
Keyboard
•
Multi-touch trackpad

## Revision history

| Date | Version | Description |
|---|---|---|
| June 2022 | 1.1 | The following has been added or updated:
• Ordering code for latest revision in Product
options on page 55, build code C00 no
longer supported
• Editorial |
| May 2021 | 1.0 | First release |

## About this document

This document is organized into chapters that are based on the modules available in the IC.

## 2.1 Document status

The document status reflects the level of maturity of the document.
| Document name | Description |
|---|---|
| Objective Product Specification (OPS) | Applies to document versions up to 1.0.
This document contains target specifications for
product development. |
| Product Specification (PS) | Applies to document versions 1.0 and higher.
This document contains final product
specifications. Nordic Semiconductor ASA reserves
the right to make changes at any time without
notice in order to improve design and supply the
best possible product. |
Table 1: Defined document names

## 2.2 Core component chapters

Every core component has a unique capitalized name or an abbreviation of its name, e.g. LED, used for
identification and reference. This name is used in chapter headings and references, and it will appear in
the C-code header file to identify the component.
The core component instance name, which is different from the core component name, is constructed
using the core component name followed by a numbered postfix, starting with 0, for example, LED0.
A postfix is normally only used if a core component can be instantiated more than once. The core
component instance name is also used in the C-code header file to identify the core component instance.
The chapters describing core components may include the following information:
•
A detailed functional description of the core component
•
Register configuration for the core component
•
Electrical specification tables, containing performance data which apply for the operating conditions
described in Recommended operating conditions on page 14.

## Product overview

This chapter contains an overview of the main features found in nPM1100.

## 3.1 Block diagram

The block diagram illustrates the overall system.

### 3.1.1 In circuit configurations

The device is configurable for different applications and battery characteristics via input pins.
Static input pins must be configured before power-on reset. Dynamic input pins may be modified during
operation under conditions described in references.

| Pin | Function | Input type | Usage reference |
|---|---|---|---|
| VTERMSET | Sets termination voltage
Battery dependent | Static (H/L) | Termination voltage
(VTERMSET) on page
21 |
| ICHG | Charge current limit | Static (resistor) | Charge current limit
(ICHG) on page 21 |
| ISET | VBUS current limit | Dynamic (H/L) | USB port detection and
VBUS current limiting on
page 15 |
| MODE | BUCK PWM mode
override | Dynamic (H/L) | BUCK mode selection
(MODE) on page 29 |
| VOUTBSETx | Two pin VOUTB voltage
configuration | Static (H/L) | Output voltage
selection (VOUTBSET0,
VOUTBSET1) on page
29 |
| SHPACT | Enables Ship mode | Dynamic (H/L)1 | Using Ship mode on
page 10 |
| SHPHLD | Disables Ship mode | Dynamic (H/L)1 | Using Ship mode on
page 10 |
Table 2: In circuit configurations
1These pins are level and hold-time controlled.

## 3.2 System description

The device has the following core components that are described in detail in the respective chapters.
•
SYSREG — System regulator on page 15
•
CHARGER — Battery charger on page 19
•
BUCK — Buck regulator on page 28
The system regulator (SYSREG) is a 5 V LDO supplied by VBUS. It generates VINT when enabled. VINT is the
internal supply for the device and available on an external pin, VSYS. SYSREG supports a wide operating
voltage range on VBUS, tolerates transient voltages up to 20 V, and implements overvoltage protection.
SYSREG also implements configurable current limiting from VBUS, and USB port detection. When VBUS
is disconnected, SYSREG ensures the device enters Ultra-Low Power mode to minimize quiescent current.
Reverse current protection is enabled when VBUS<VBAT. See SYSREG — System regulator on page 15
for more information and electrical parameters.
The battery charger (CHARGER) is a JEITA compatible linear battery charger for Li-ion/Li-poly batteries.
CHARGER controls the charge cycle using a standard Li-ion charge profile. CHARGER implements dynamic
power-path management regulating current in and out of the battery, depending on system requirements.
Charge current and charge termination voltage can be set via the ICHG and VTERMSET pins respectively.
LED drivers for charging indication and charging error indication are implemented in CHARGER. See
CHARGER — Battery charger on page 19 for more information and electrical parameters.
The buck regulator (BUCK) is a step-down DC/DC regulator with PWM and hysteretic modes with
automatic control for optimum efficiency and manual enable of PWM mode to reduce voltage ripple

VOUTSET1) for different application circuit requirements. BUCK is supplied by VINT (from SYSREG or the
battery). See BUCK — Buck regulator on page 28 for more information and electrical parameters.
The device also features Ship mode, the lowest quiescent current state. It disconnects the battery from
the system and reduces the quiescent current of the device to extend battery life when products are in
storage. See Using Ship mode on page 10 and Charging and Error LED drivers on page 11 for more
information.

## 3.3 Power-on reset (POR) and brownout reset (BOR)

When one of the following conditions are met, a power-on reset (POR) occurs.
VBUS voltage rises above VBUSPOR
•
VBAT voltage rises above VBATPOR
•
When both of the following conditions are met, a brownout reset (BOR) occurs.
VBUS voltage falls below VBUSBOR
•
VBAT voltage falls below VBATBOR
•
BOR may occur if both supply voltages are below the maximum of the parameter range. BOR occurs if
both supply voltages are below the minimum of the parameter range.
The device is held in reset, or System OFF, when both supply voltages VBAT and VBUS are below
minimum thresholds.

## 3.4 DPPM — Dynamic power-path management

Dynamic power-path management (DPPM) is a feature that regulates internal voltage (VINT) as system
load (ISYS) changes to maintain supply to the application circuit (supplied by the VSYS and VOUTB pins).
CHARGER applies DPPM during charging, after charging completes, or when the VBUS pin is disconnected,
to dynamically control current in and out of the battery. See DPPM — Dynamic power-path management
on page 23.

## 3.5 Using Ship mode

Ship mode isolates the battery, reducing quiescent current.
To enter Ship mode, SHPACT must be set high for a minimum period of tactiveToShip when VBUS is
disconnected and SHPHLD held high (VIH). SHPACT has an internal pull-down resistor. SHIPACT can be
connected to a microcontroller GPIO (using logic levels in the range VIL and VIH) or to a PCB test pin for
activation at the end of production.
Note:  VBUS must be discharged to below minimum level VBUSMIN which may require waiting for
any capacitive discharge before activating SHPACT.
There are two ways to exit Ship mode. Either connect the USB (VBUS) or set SHPHLD low for a minimum
period of tshipToActive. The battery supply (VBAT) is used to hold SHPHLD high through a weak pull-up
resistor when Ship mode is enabled. A circuit to pull SHPHLD down is optional (see the Button switch
shown in the following figure). If no pull-down circuit is present, Ship mode is exited when VBUS is
connected.
If Ship mode is not required, then SHPACT and SHPHLD pins may be tied to AVSS.

## 3.6 Thermal protection

The device implements thermal regulation based on battery temperature, see Battery thermal protection
using NTC thermistor (NTC) on page 21 and Charger thermal regulation on page 22.
In addition to battery thermal protection and charger thermal regulation, a global thermal shutdown
based on die temperature is implemented when die temperature exceeds the operating temperature
range, see TSD. All device functions are disabled in thermal shutdown. The device functions are re-enabled
when the temperature is sufficiently reduced according to a hysteresis TSDHYST.

## 3.7 Battery considerations

The charger can only be used with Li-ion/Li-poly rechargeable batteries.
Battery packs connected to the VBAT pin must contain the following protection circuitry:
•
Overcharge protection
•
Undervoltage protection
•
Overcurrent discharge fuse
•
Thermal fuse to protect from overtemperature (if NTC thermistor is not present)

## 3.8 Charging and Error LED drivers

CHARGER controls the CHG and ERR pins, which are used to drive LEDs and/or signal status to an external
circuit.
See Charging indication (CHG) and charging error indication (ERR) on page 23 for more information.

## 3.9 System electrical parameters

| Symbol | Description M | in. | Typ. | Max. | Unit |
|---|---|---|---|---|---|
| IQ
SHIP | Ship mode quiescent current | - | 460 | - | nA |
| IQ
BAT | Quiescent current, battery operation, no load, MODE =
LOW, VBUS disconnected | - | 800 | - | nA |
| TSD | Thermal shutdown threshold | - | 120 | - | °C |
| TSD
HYST | Thermal shutdown hysteresis | - | 10 | - | °C |
| V
IH | Input HIGH | 1.1 | - | VINT | V |
| V
IL | Input LOW | 0 | - | 0.4 | V |
| R
SHPACT | Internal resistance between SHPACT and AVSS |  | 500 |  | kΩ |
| t
activeToShip | Duration SHPACT must be held high to enable Ship mode | 200 |  |  | ms |
| t
shipToActive | Duration SHPHLD must be held low to disable Ship mode | 200 |  |  | ms |
Table 3: System electrical parameters

## 3.10 System efficiency

Described here is the characterization of the power path from the battery supply (VBAT) to the BUCK
output (VOUTB) under different battery voltages, output voltages, and load current conditions.
In the following figure, the load current is swept from 1 µA to 150 mA and back to capture mode change
hysteresis.

## Absolute maximum ratings

Maximum ratings are the extreme limits to which the chip can be exposed for a limited amount of time
without permanently damaging it. Exposure to absolute maximum ratings for prolonged periods of time
may affect the reliability of the device.
| Pin | Note | Min. | Max. | Unit |
|---|---|---|---|---|
| VBUS | Power | -0.3 | 20 | V |
| VBAT | Power | -0.3 | 5.5 | V |
| VSYS, DEC, SW |  | -0.3 | 5.5 | V |
| AVSS, PVSS | Power |  | 0 | V |
| VANA
I/O | Analog I/O
D-, D+, NTC, ICHG, VOUTB | -0.3 | VINT + 0.3 | V |
| VDIG
I/O | Digital I/O
VOUTBSET0, VOUTBSET1, VTERMSET, SHPHLD,
SHPACT, ISET, ERR, CHG, MODE | -0.3 | VINT + 0.3 | V |
Table 4: Pin voltage
|  | Note | Min. | Max. | Unit |
|---|---|---|---|---|
| Storage
temperature |  | -40 | +125 | °C |
| MSL | Moisture Sensitivity Level |  | 2 |  |
| ESD HBM | Human Body Model Class 2 |  | 2 | kV |
| ESD CDM | Charged Device Model |  | 500 | V |
Table 5: Environmental (WLCSP package)

## Recommended operating conditions

The operating conditions are the physical parameters that the chip can operate within.
| Symbol | Parameter | Notes | Min. | Nom. | Max. | Unit |
|---|---|---|---|---|---|---|
| VBUS
OP | Supply voltage |  | 4.1 | 5 | 6.7 | V |
| VBAT
OP | Battery voltage |  | 2.30 |  | 4.35 | V |
| T
J | Junction temperature |  | -40 |  | +125 | °C |
| T
O | Operating temperature | Ambient | -40 |  | +85 | °C |
Table 6: Recommended operating conditions

## 5.1 Dissipation ratings

Thermal resistances and thermal characterization parameters as defined by JESD51-7 are shown in the
following table.
| Symbol | Parameter | WLCSP
25 pins | Units |
|---|---|---|---|
| R
ϴJA | Junction-to-ambient thermal resistance | 50.7 | °C/W |
| R
ϴJC(top) | Junction-to-case (top) thermal resistance | 9.2 | °C/W |
| R
ϴJB | Junction-to-board thermal resistance | 22.6 | °C/W |
| Ψ
JT | Junction-to-top characterization parameter | 1.05 | °C/W |
| Ψ
JB | Junction-to-board characterization parameter | 23 | °C/W |
Table 7: Recommended operating conditions

## 5.2 WLCSP light sensitivity

WLCSP package is sensitive to visible and near infrared light, which means that a final product design must
shield the chip properly.

## Core components

## 6.1 SYSREG — System regulator

The input voltage to the system voltage regulator (SYSREG) is supplied by VBUS. VBUS voltage is supplied
by AC wall adapters or USB ports.
SYSREG is a linear voltage regulator (LDO) that supplies VINT when the device is in normal state.
Features of SYSREG are the following:
5 V linear voltage regulator (LDO) supplying VINT when VBUS is connected
•
•
Operating voltage up to 6.7 V
•
Overvoltage protection to 20 V
USB port detection and control pin for setting the current limit on VBUS
•
Note:  The VSYS and DEC pins must not be externally supplied.

### 6.1.1 USB port detection and VBUS current limiting

The device supports automatic detection of USB port type in line with the Battery Charging Specification
v1.2 found on usb.org.
Primary detection is performed for Standard Downstream Port (SDP), Dedicated Charging Port (DCP), and
Charging Downstream Port (CDP) USB ports. The detection sequence starts once VBUS is connected and
completes after TCONN0 .
If SDP is detected, the VBUS current limit is set to 100 mA. An external microcontroller with a USB
interface can negotiate a 500 mA limit with the USB host. It then raises the VBUS current limit using a
GPIO to control ISET. This is referred to as USB port negotiation.
If DCP/CDP is detected, the VBUS current limit is set to 500 mA. In this case, ISET configuration is
ignored.
It is possible to configure the device to set the VBUS current limit to either 100 mA or 500 mA using ISET
and disabling USB port detection.
The following table describes ISET, D+, and D- configurations to fix VBUS current limit or set VBUS
current limit based on either USB port detection or USB port negotiation.

| Limit set method | Pin configuration | VBUS current limit |
|---|---|---|
| Fixed 100 mA | ISET = D- = AVSS
D+ = NC | 100 mA |
| Fixed 500 mA | ISET = VSYS
D- = AVSS
D+ = NC | 500 mA |
| USB port detection | ISET = AVSS
D+ and D- are connected to host | 100 mA if SDP detected
500 mA if DCP/CDP detected |
| USB port detection and
negotiation (requires a USB
enabled microcontroller) | ISET = microcontroller GPIO
D+ and D- connected to USB
host | 100 mA if SDP detected, ISET =
LOW
500 mA if SDP detected, ISET =
HIGH
500 mA if DCP/CDP |
Table 8: Pin configuration for VBUS current limit
When a microcontroller is controlling ISET with GPIO for USB port negotiation, ISET must be set
LOW on reset and whenever USB is disconnected. ISET is only set HIGH when the USB port is SDP and
negotiation for a higher current limit is complete.
See the circuit schematics in the Reference circuitry on page 44 for designs illustrating these
configurations.

### 6.1.2 SYSREG resistance and output voltage

SYSREG regulates the VINT voltage to VINTREG. When the VBUS pin voltage is below VINTREG, there is
typically RONREG resistance between VBUS and VINT.

### 6.1.3 VBUS overvoltage and undervoltage protection

The overvoltage threshold for VBUS is VBUSOVP. The undervoltage threshold for VBUS is VBUSMIN.
SYSREG is disabled when VBUS voltage is above the overvoltage threshold VBUSOVP, or below the
undervoltage threshold VBUSMIN. This isolates VBUS and prevents current flowing from VINT to VBUS.

### 6.1.4 VBUS disconnect

SYSREG isolates VBUS from VINT when VBUS is disconnected and the voltage drops below VBUSMIN.
When VBUS reaches VBUSULP, the device enters an ultra-low power (ULP) operation mode. This takes
TDISCONN, dependent on capacitive load on VBUS. The device stays in a ULP mode while VBUS is under
VBUSULP.

### 6.1.5 Electrical parameters

| Symbol | Description | Min. | Typ. | Max. | Units |
|---|---|---|---|---|---|
| IBUS
LIM1 | Max VBUS input current, CDP/DCP USB or ISET =
HIGH | 450 | - | 500 | mA |

| Symbol | Description | Min. | Typ. | Max. | Units |
|---|---|---|---|---|---|
| IBUS
LIM0 | Max VBUS input current, SDP USB and ISET = LOW,
25°C | 90 | - | 100 | mA |
| VINT
REG | Regulated VINT voltage from SYSREG, VBUS = 6 V |  | 5.2 |  | V |
| RON
REG | SYSREG on resistance, ISET = HIGH | - | 440 | 720 | mΩ |
| VBUS
OVP | Overvoltage protection threshold |  | 6.9 |  | V |
| VBUS
MIN | Undervoltage threshold |  | 3.9 |  | V |
| VBUS
ULP | Threshold for entering ULP mode |  | 1.8 |  | V |
| VBUS
POR | Power-on reset release voltage for VBUS |  | 3.9 |  | V |
| VBUS
BOR | Brownout reset trigger voltage for VBUS1 |  | 3.8 |  | V |
| T
CONN0 | Time for USB detection, ISET = LOW |  | - | 700 | ms |
| T
CONN1 | Time for VINT to settle after VBUS connection, ISET =
HIGH, no load | - | 1.2 |  | ms |
| T
DISCONN | Time for system to reach ULP mode after VBUS
disconnect, C = 10 µF
VBUS | - | 110 |  | ms |
Table 9: Electrical parameters
1Device enters BOR only if (V(VBUS) < VBUSBOR) AND (V(VBAT) < VBATBOR).

### 6.1.6 Electrical characteristics

The following graphs show SYSREG electrical characteristics.

## 6.2 CHARGER — Battery charger

The battery charger is suitable for any general purpose applications with lithium-ion/lithium-polymer
battery types.
The main features of the battery charger are the following:
•
Linear charger for Li-ion/Li-poly battery chemistries
Configurable charge current with a resistor connected to the ICHG pin (from 20 mA to 400 mA)
•
•
Bidirectional power FET for dynamic power-path management
Active current limitation when VBAT supplies VINT
•
Selectable termination voltage of 4.1 V or 4.2 V through the VTERMSET pin
•
•
Automatic trickle, constant current, constant voltage, and end-of-charge/recharge cycle
•
JEITA compliant battery thermal protection (NTC) with standard and extended temperature range

### 6.2.1 Charging cycle

Battery charging starts after a VBUS connection and battery detection, see Battery detection and UVLO on
page 20.
If a battery is found, trickle charging begins. Fast charging starts when the battery voltage is above
VTRICKLE_FAST. After the battery voltage reaches VTERM, the charger enters constant voltage charging. The
battery voltage is maintained while monitoring current flow into the battery. When the current into the
battery drops below ITERM, charging is complete. The charger waits until the battery voltage is below
VRECHARGE before starting a new charging cycle.
To charge the battery, VBUS voltage must be higher than VBAT voltage during the charge cycle. This means
VBUS must be VBUS(V) > VBAT(V) + VDROPOUT_VBUS. If this condition is not met the charge cycle stops.

VBUS connect event
Battery detection
Battery detected
Trickle charging
VBAT ≥ V
TRICKLEFAST
Fast charging
VBAT ≥ V
TERM
Constant voltage charging
IBAT ≤ I
TERM
Charging complete
VBAT < V
RECHARGE
V
I
| V
V
TERM
V
TRICKLEFAS
_
t
Trickle Fast charge Constant voltage charge Charging complete |  |  |  |
|---|---|---|---|
| Trickle |  | Fast charge | Constant voltage charge |
ICHGLIM
ITRICKLE
ITERM
charge

### 6.2.2 Battery detection and UVLO

Battery detection and undervoltage lockout (UVLO) release is run before charging starts.
The charger waits until a battery is detected before charging. If UVLO release fails, then the charger retries
every 500 ms.
Note:  UVLO release refers to a UVLO circuit implemented in the battery pack. The device does not
have an undervoltage lockout circuit and it must be implemented in the battery pack to protect
against battery failure due to long term discharge.

### 6.2.3 Termination voltage (VTERMSET)

The termination voltage, VTERM, is set using VTERMSET to support two values of battery charging
termination voltage.
| VTERMSET | V threshold
TERM |
|---|---|
| LOW | 4.1 V |
| HIGH | 4.2 V |
Table 10: VTERMSET

### 6.2.4 Termination and trickle charge current

Termination current and trickle charge current are set to a percentage of the charge current limit (ICHGLIM).
See Electrical parameters on page 24 for the limits.

### 6.2.5 Charge current limit (ICHG)

The charge current limit is set between 20 mA and 400 mA by connecting the RICHG resistor to the ICHG
and AVSS pins.
The following equation gives the resistance to be connected based on the ICHGLIM.
The following apply when the RICHG resistor is between 0 Ω and 30 kΩ.
•
ICHGLIM is the fast charge current limit in Amps
RICHG is the resistance to be connected between the ICHG and AVSS pins in Ω
•
Common values are provided in the following table.
| R resistor value
ICHG | Nominal charge current limit,
I
CHGLIM | Error |
|---|---|---|
| 0 (short to AVSS) | 400 mA | ± I %
CHGACC |
| 1.5 kΩ | 200 mA | ± (I + R )%
CHGACC ICHGACC |
| 4.7 kΩ | 100 mA | ± (I + R )%
CHGACC ICHGACC |
| 11 kΩ | 50 mA | ± (I + R )%
CHGACC ICHGACC |
| 30 kΩ | 20 mA | ± (I + R )%
CHGACC ICHGACC |
Table 11: Common charge current values
Note:  ICHGLIM must be set at or below the safe charge current limit of the battery according to the
battery specification.

### 6.2.6 Battery thermal protection using NTC thermistor (NTC)

•
Using a battery pack with an integrated NTC thermistor
Connecting a thermistor between the NTC pin and the AVSS pin
•
The thermistor needs to have thermal contact with the battery and preferably within the battery pack.
Recommended values for the NTC thermistor are found in the following table.
| Parameter | Value | Unit |
|---|---|---|
| Nominal resistance at 25°C | 10 | kΩ |
| Resistance accuracy | 1 | % |
| B25/50 constant | 3380 | Kelvin |
| B25/85 constant | 3434 to 3435 | Kelvin |
| B constant accuracy | 1 | % |
Table 12: Recommended NTC thermistor values
If the thermal protection feature is not used, then a 10 kΩ, ≤20% accuracy resistor should be connected
between NTC and AVSS pins.
To provide JEITA compliant thermal protection, the charge current limit and termination voltage are
adjusted according to the NTC thermistor measurement.
| Temperature region | Battery temperature | Charging current | Termination voltage |
|---|---|---|---|
| Cold | T < 0°C | 0 (OFF) | NA |
| Cool | 0°C < T < 10°C | I
REDUCED | V
TERM |
| Nominal | 10°C < T < 45°C | I
CHGLIM | V
TERM |
| Warm | 45°C < T < 60°C | I
CHGLIM | V -V
TERM THIGH DELTA
_ |
| Hot | T > 60°C | 0 (OFF) | NA |
Table 13: Battery temperature ranges

### 6.2.7 Charger thermal regulation

If the device junction temperature exceeds THIGH and CHARGER is in Fast Charge mode, the charge current
is reduced to IREDUCED.

### 6.2.8 Charger error conditions

A CHARGER error condition occurs when one of the following are present:
A battery short (VBAT to AVSS)
•
•
Battery voltage lower than VBATCHARGEMIN after battery detection due to a fault with the battery
•
Trickle charge timeout; see TOUTTRICKLE
•
Constant voltage charge/fast charge timeout; see TOUTCHARGE
•
Device internal error occurs when CHARGER is self-checking
After an error is detected, CHARGER is disabled, the charging error indication is activated, and the charging
indication is deactivated. Error conditions are cleared when VBUS is disconnected and reconnected again.
Note:  The constant voltage/fast charge timeout is the combined time spent in both constant

### 6.2.9 Charging indication (CHG) and charging error indication (ERR)

The charging indication pin CHG and charging error indication pin ERR sink 5 mA of current when active.
They are high impedance when disabled. This is suitable for driving LEDs or connecting to host GPIOs in a
weak pull-up configuration.
| VSYS
CHG
ERR |  |
|---|---|
Note:  To configure both LED indication and connection to a host, the GPIO input voltage range
tolerance must be met, or an external circuit may be required. See Reference circuitry on page
44.
The charging indication pin, CHG, is active while the battery is charging.
The charging error indication pin, ERR, is activated when an error occurs, see Charger error conditions on
page 22.

### 6.2.10 DPPM — Dynamic power-path management

CHARGER manages battery current flow to maintain VINT voltage.
The system load requirements are prioritized over battery charge current when VBUS is connected and
the battery is charging. The battery is isolated when VBUS is connected and the battery is fully charged.
SYSREG supplies the load unless the load exceeds SYSREG limits. When VBUS is disconnected, CHARGER
switches to battery supply.
During charging, if the combined current load (ILOAD) on VINT (including BUCK input current) and VBAT
(ICHG) exceeds the current provided by SYSREG (ILIM), the battery charge current decreases to maintain the
VINT voltage. The battery charger reduces the current to maintain the internal voltage: VINT = V(VBAT )+

VDROPOUT_CHARGER. If more current is required, CHARGER enters Supplement mode, switching to provide
current from the battery, up to IBATLIM.
If a charge cycle ends and ILOAD exceeds ILIM, CHARGER connects the battery and enters Supplement mode
to maintain VINT.
When VBUS and the battery are connected, the maximum supported load is ILIM + IBATLIM.
When VBUS is disconnected, CHARGER sources current for VINT from the battery. In Supplement mode, or
when VBUS is disconnected, VINT voltage is the same as the battery voltage.
| VBUS
connected | Battery
connected | Load | CHARGER | VINT supply | VINT voltage |
|---|---|---|---|---|---|
| Yes | Yes | (I + I ) < I
LOAD CHGLIM LIM | Charging | VBUS | V(VBUS) |
| Yes | Yes | (I + I ) > I
LOAD CHGLIM LIM
I < I
LOAD LIM | Charging
(I reduced)
CHG | VBUS | V(VBAT) +
VDROPOUT
CHARGER |
| Yes | Yes | I > I
LOAD LIM | Supplement
mode | VBUS and
VBAT | V(VBAT)1 |
| Yes | No | I < I
LOAD LIM | N/A | VBUS | V(VBUS) |
| No | Yes | I ≤ IBAT
LOAD LIM | N/A | VBAT | V(VBAT)1 |
Table 14: Battery supply
1CHARGER has a resistance of RONCHARGER between VBAT and VINT. The voltage drop from VBAT to VINT
is IBAT x RONCHARGER, where IBAT is the current being drawn from the battery.

### 6.2.11 Electrical parameters

| Symbol | Description | Min. | Typ. | Max. | Unit |
|---|---|---|---|---|---|
| I
CHGACC | Fast Charge current accuracy, 0.1% accuracy
external resistor |  | ±10 |  | % |
| V
TERM0 | Termination voltage, VTERMSET = LOW | - | 4.1 | - | V |
| V
TERM1 | Termination voltage, VTERMSET = HIGH | - | 4.2 | - | V |
| V
TERMACC0 | Termination voltage accuracy, T = 25°C
ambient
Termination voltage accuracy | -0.5
-1 | -
- | 0.5
+1 | %
% |
| V
THIGH DELTA
_ | VTERM voltage reduction at high temperature |  | 100 |  | mV |
| I
TERM | Termination current | 8 | 10 | 12 | % of
ICHG |
| I
TRICKLE | Trickle charge current |  | 10 |  | % of
ICHG |
| I
REDUCED | Fast charge current when device junction
temperature is above T or battery
HIGH
temperature is below T
NTCCOOL | - | 50 | - | % of
ICHG |

| Symbol | Description | Min. | Typ. | Max. | Unit |
|---|---|---|---|---|---|
| THIGH | High temperature threshold | - | 100 | - | °C |
| THIGH
HYST | High temperature hysteresis | - | 10 | - | °C |
| V
TRICKLE FAST
_ | Trickle to Fast Charge threshold | - | 2.9 | - | V |
| V
RECHARGE | Recharge threshold | - | 97 | - | % of
VTERM |
| VBAT
CHARGEMIN | Minimum voltage during charge | - | 2.1 | - | V |
| TOUT
TRICKLE | Trickle charging timeout | - | 10 | - | min |
| TOUT
CHARGE | Timeout for Fast charging and constant current
charging | - | 7 | - | hour |
| V
DROPOUT CHARGER
_ | VINT - VBAT voltage for charging | - | 50 | - | mV |
| V
DROPOUT VBUS
_ | Minimum VBUS - VBAT voltage for charging | - | 140 | - | mV |
| T
REDETECT | Period between detection events | - | 500 | - | ms |
| IBAT
LIM | Output current limit from battery in discharge | - | 660 | - | mA |
| RON
CHARGER | CHARGER resistance between VBAT and VINT in
Discharge, VBAT = 3.7 V | - | 130 | 230 | mΩ |
| VBAT
POR | Power-on reset release voltage for VBAT | - | 2.7 | - | V |
| VBAT
BOR | Brownout reset trigger voltage for VBAT 1 | - | 2.5 | - | V |
| I
SINK | DC current (CHG and ERR) | - | 5 | - | mA |
| TNTC
COLD | JEITA cold temperature threshold (Thermistor: 10
kΩ, B25/50=3380 K) | - | 0 | - | °C |
| RNTC
COLD FALLING
_ | Resistance threshold from cool to cold | 25.53 | 27.28 | 29.13 | kΩ |
| RNTC
COLD RISING
_ | Resistance threshold from cold to cool | 23.10 | 26.00 | 28.20 | kΩ |
| TNTC
COOL | JEITA cool temperature threshold (Thermistor: 10
kΩ, B25/50=3380 K) | - | 10 | - | °C |
| RNTC
COOL FALLING
_ | Resistance threshold from nom. to cool | 16.80 | 18.00 | 19.20 | kΩ |
| RNTC
COOL RISING
_ | Resistance threshold from cool to nom. | 15.50 | 17.10 | 18.60 | kΩ |
| TNTC
WARM | JEITA warm temperature threshold (Thermistor:
10 kΩ, B25/50=3380 K) | - | 45 | - | °C |
| RNTC
WARM FALLING
_ | Resistance threshold from warm to nom. | 4.86 | 5.13 | 5.43 | kΩ |
| RNTC
WARM RISING
_ | Resistance threshold from nom. to warm | 4.68 | 4.92 | 5.17 | kΩ |
| TNTC
HOT | JEITA hot temperature threshold (Thermistor: 10
kΩ, B25/50=3380 K) | - | 60 | - | °C |
| RNTC
HOT FALLING
_ | Resistance threshold from hot to warm | 3.04 | 3.19 | 3.35 | kΩ |
| RNTC
HOT RISING
_ | Resistance threshold from warm to hot | 2.90 | 3.02 | 3.15 | kΩ |
Table 15: Charger electrical parameters
1Device enters BOR only if (V(VBUS) < VBUSBOR) AND (V(VBAT) < VBATBOR).

### 6.2.12 Electrical characteristics

The following graphs show CHARGER electrical characteristics.

## 6.3 BUCK — Buck regulator

BUCK is a step-down DC/DC voltage regulator with the following features:
•
High efficiency (low IQ) and low noise operation
•
PWM and Hysteretic modes with automatic switching based on load
MODE control pin for forcing PWM mode to minimize output voltage ripple
•

When VINT is above VINTBUCKMIN, the buck regulator is enabled and its output voltage is available at
VOUTB.
BUCK features two modes of operation: hysteretic and PWM. Hysteretic mode offers efficiency for the
full range of supported load currents. PWM mode provides a clean supply operation due to a constant
switching frequency, FBUCK. This provides optimal coexistence with RF circuits. BUCK can automatically
change between Hysteretic and PWM modes. Modes are controlled by the MODE pin. The state of the
MODE pin can be changed at any time.

### 6.3.1 Output voltage selection (VOUTBSET0, VOUTBSET1)

BUCK output voltage selection pins VOUTBSET0 and VOUTBSET1 should be hardwired to DEC, VSYS, or
AVSS. Do not toggle these pins during operation.
| VOUTBSET1 | VOUTBSET0 | VOUTB voltage |
|---|---|---|
| LOW | LOW | 1.8 V |
| LOW | HIGH | 2.1 V |
| HIGH | LOW | 2.7 V |
| HIGH | HIGH | 3.0 V |
Table 16: Output voltage selection
For BUCK to supply the desired output voltage, VINT must be VDROPOUT_BUCK greater than the voltage on
VOUTB.
When supplied from battery, the following equation gives the VINT:
VINT = VBAT – IBAT x RONCHARGER
Here, IBAT is the current being drawn from the battery.

### 6.3.2 BUCK mode selection (MODE)

In Automatic mode, BUCK selects Hysteretic mode for low load currents, and PWM mode for high load
currents.
This maximizes efficiency over the full range of supported load currents. In PWM mode, BUCK provides
a clean supply operation due to constant switching frequency and lower voltage ripple. This allows for
optimal coexistence with RF circuits. The MODE pin can be changed at any time.
| MODE | BUCK operation mode |
|---|---|
| LOW | Automatic selection between Hysteretic and PWM
modes |
| HIGH | PWM mode |
Table 17: BUCK mode selection

### 6.3.3 Component selection

Recommended values for the inductor are shown in the following table.

| Parameter | Value | Units |
|---|---|---|
| Nominal inductance | 2.2 | μH |
| Inductor tolerance | ≤ 20 | % |
| DC resistance (DCR) | ≤ 400 | mΩ |
| Saturation current (l )
sat | ≥ 350 | mA |
| Maximum current (l )
max | ≥ 350 | mA |
Table 18: Inductor selection
The following table shows the minimum and maximum effective capacitance at VOUTB.
| Recommended nominal capacitor | Min. | Max. |
|---|---|---|
| 10 µF | 6 µF | 20 µF |
Table 19: Output capacitor selection

### 6.3.4 Electrical parameters

| Symbol | Description | Min. | Typ. | Max. | Unit |
|---|---|---|---|---|---|
| VOUTB
ACC | VOUTB accuracy under static conditions; no change
in supply voltage, load current, or Buck operating
mode | -2 | - | 8 | % |
| IOUTB
SHORT | Short circuit current limit | - | - | 400 | mA |
| I
PWMTHRES | Load current threshold from Hysteretic to PWM
mode (MODE = LOW) |  | 90 |  | mA |
| I
HYSTTHRES | Load current threshold from PWM to Hysteretic
mode (MODE = LOW) |  | 40 |  | mA |
| VOUTB
RIPPLE HYST
_ | VOUTB ripple, MODE = HIGH or load current above
I
PWMTHRES | - | - | 10 | mVpp |
| VOUTB
RIPPLE HYST
_ | VOUT ripple, MODE = LOW and load current below
I
PWMTHRES | - | - | 80 | mVpp |
| EFF
BUCK | Efficiency, VOUTBSET = 11 (VOUTB = 3.0 V), VINT =
3.7 V, IOUTB = 100 mA | - | 93.5 | - | % |
| V
DROPOUT BUCK
_ | Dropout voltage, V(VOUTB) - VINT | - | 0.41 |  | V |
| F
BUCK | Switching frequency for PWM mode | - | 3.6 | - | MHz |
| T
PWMMODE | Hysteretic to PWM mode transition time on MODE
pin toggle | - | - | 55 | μs |
| T
HYSTMODE | PWM to Hysteretic mode transition time on MODE
pin toggle | - | - | 25 | μs |
| T
PWM | Hysteretic to PWM mode transition time | - | - | 90 | μs |

| Symbol | Description | Min. | Typ. | Max. | Unit |
|---|---|---|---|---|---|
| T
HYST | PWM to Hysteretic mode transition time | - | - | 35 | μs |
| T
SETTLE | Settling time to within 1% after load transient of 0
A to 100 mA | - | - | 20 | μs |
| VINT
BUCKMIN | Minimum VINT voltage for enabling BUCK | - | 2.8 | - | V |
Table 20: Electrical parameters

### 6.3.5 Electrical characteristics

The following graphs show BUCK electrical characteristics.

## Application

The following application example uses nPM1100 and an nRF5x wireless System on Chip (SoC). Any nRF52
or nRF53 series device with USB can be configured in the same way as this application. When using a
device without USB, or for other configurations, see Reference circuitry on page 44.
The example application is for a design with the following configuration and features:
•
nPM1100 BUCK regulator supplies the nRF5x device
•
USB current limit negotiation
•
Charging status monitoring using SoC GPIOs
•
ICHG and VTERM configuration
•
NTC thermistor in the battery pack
•
Ship mode
•
Battery monitoring circuit and low battery indication LED (this requires the device to sample the
battery voltage; software is not described here)

## 7.1 Schematic

## 7.2 Supplying from BUCK

An application should not be supplied directly from VBAT because it can disturb the battery charging
process and may cause incorrect behavior from the charger. Instead, VOUTB and/or VSYS should be used
to supply an application.

## 7.3 USB port negotiation

nRF5x can connect to a USB host.
Port negotiation can be performed after nPM1100 port detection. The nRF5x device and nPM1100 are
both connected to USB in the application example. nPM1100 detects SDP or CDP/DCP. If SDP is detected,
the USB device can negotiate with the USB host for higher current from VBUS.
D+ and D- pins are connected to both nPM1100 and nRF5x. The nRF5x SoC must wait until nPM1100
•
completes port detection before enabling its USB port. See USB port detection and VBUS current
limiting on page 15 for port detection time after VBUS connection.
An nRF5x GPIO is connected to the ISET pin and sets the VBUS current limit after negotiation. If CDP
•
or DCP is detected, then a 500 mA limit is automatically set regardless of ISET state.
VBUS is supplied to both nPM1100 and nRF5x to supply nPM1100 SYSREG and the nRF5x VBUS
•
regulator.
See USB port detection and VBUS current limiting on page 15 for a detailed description.

## 7.4 CHG and ERR

Pins CHG and ERR indicate charging and error states. See Charging indication (CHG) and charging error
indication (ERR) on page 23 and Charger error conditions on page 22.

## 7.5 Termination voltage and current

The termination voltage is configured to 4.2 V via the VTERMSET pin. See Termination voltage
(VTERMSET) on page 21.
Charge current is configured to 200 mA (±10%) using a 1.5 kΩ (1%) resistor to ground on the ICHG pin.
See Charge current limit (ICHG) on page 21.

## 7.6 NTC configuration

The NTC pin is connected to an external NTC thermistor which should be placed with thermal coupling
to the battery pack. See Battery thermal protection using NTC thermistor (NTC) on page 21 for more
information.

## 7.7 Ship mode

Ship mode is enabled at production time via an off-board circuit with a probe point on the SHIPACT pin.
An external button is in the circuit to exit Ship mode. If another circuit is present instead of a button, any
signal that is able to pull the SHIPHLD pin low for the required period can be connected to that net. See
Using Ship mode on page 10 for more information.

## 7.8 Battery monitoring and low battery indication

The battery monitoring circuit allows the battery voltage to be sampled by the nRF5x ADC.
The transistors enable battery voltage sensing through a resistive divider. When not sampling, the
transistors prevent current leakage to ground. The circuit is designed to ensure the voltage range on an
analog input pin over the battery voltage is within the limits required by the nRF5x GPIO and ADC. A
battery voltage of 2.8 V to 4.2 V is scaled down to 360 mV to 540 mV at P0.xx for sampling.
If software on nRF5x determines that the battery on nPM1100 is low, the Low Bat LED can be switched
on via GPIO. This circuit sources the LED current from VSYS. VSYS will not be supplied after VBAT drops
below VBATBOR because CHARGER will isolate the battery when a brownout reset occurs. See Power-on
reset (POR) and brownout reset (BOR) on page 10.

## Hardware and layout

## 8.1 Ball assignments

The ball assignment figure and table describe the assignments for this variant of the chip.
| Pin | Name | Function | Description | Recommended
usage |
|---|---|---|---|---|
| A1 | D- | Analog input | USB D- data line |  |
| A2 | D+ | Analog input | USB D+ data line |  |
| A3 | DEC | Power | System decoupling capacitor |  |
| A4 | SW | Power | BUCK converter output (to
inductor) |  |
| A5 | PVSS | Power | Ground (DC/DC) |  |
| B1 | VBUS | Power | Input supply |  |
| B2 | VBUS | Power | Input supply |  |
| B3 | VOUTBSET1 | Digital I/O | BUCK regulator output voltage
selection | Toggle only when the
device is in Power
OFF |
| B4 | VOUTBSET0 | Digital I/O | BUCK regulator output voltage
selection | Toggle only when the
device is in Power
OFF |
| B5 | VOUTB | Power | BUCK regulator output |  |
| C1 | VSYS | Power | System voltage output;
automatically enabled after power-
on reset |  |
| C2 | VSYS | Power | System voltage output;
automatically enabled after power-
on reset |  |

| Pin | Name | Function | Description | Recommended
usage |
|---|---|---|---|---|
| C3 | VTERMSET | Digital I/O | Battery charging termination
voltage selection:
0 to 4.10 V
1 to 4.20 V | Toggle only when the
device is in Power
OFF |
| C4 | AVSS | Power | Ground |  |
| C5 | AVSS | Power | Ground |  |
| D1 | VBAT | Power | Battery |  |
| D2 | VBAT | Power | Battery |  |
| D3 | SHPHLD | Digital I/O | Shipping mode hold |  |
| D4 | SHPACT | Digital I/O | Shipping mode activate |  |
| D5 | ISET | Digital I/O | VBUS current limit selection:
0 mA to 100 mA (SDP mode only)
1 mA to 500 mA |  |
| E1 | NTC | Analog input | NTC resistor |  |
| E2 | ICHG | Analog input | Charge current limiting resistor |  |
| E3 | ERR | Digital OUT | Open-drain LED driver; enabled
when error condition in charging |  |
| E4 | CHG | Digital OUT | Open-drain LED driver; enabled
when battery is charging |  |
| E5 | MODE | Digital I/O | 0 - automatic
1 - Forced PWM |  |
Table 21: Pin assignments
Note:  VOUTBSET1 and VOUTBSET0 balls are located close to AVSS, DEC, and VSYS to allow
connection to tracks on the PCB without any via holes.

## 8.2 Mechanical specifications

The mechanical specifications for the package shows the dimensions in millimeters.

### 8.2.1 WLCSP 2.075x2.075 mm package

Dimensions in millimeters for the WLCSP 2.075x2.075 mm package.

|  | A | A1 | A2 | b | D | E | D2 | E2 | d | e | K | L |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Min. | 0.406 | 0.14 | 0.266 | 0.195 |  |  |  |  |  |  |  |  |
| Nom. | 0.464 |  | 0.294 |  | 2.075 | 2.075 | 1.6 | 1.6 | 0.4 | 0.4 |  |  |
| Max. | 0.522 | 0.2 | 0.322 | 0.255 |  |  |  |  |  |  |  |  |
Table 22: WLCSP dimensions in millimeters

## 8.3 Reference circuitry

Documentation for the different package reference circuits, including Altium Designer files, PCB layout
files, and PCB production files can be downloaded from www.nordicsemi.com.
The following reference circuits for nPM1100 show the schematics and components to support different
configurations in a design.

|  | Configuration 1 | Configuration 2 | Configuration 3 |
|---|---|---|---|
| Description | Minimal configuration
Fixed 100 mA VBUS limit | Minimal configuration
Fixed 500 mA VBUS limit | Normal configuration
USB port detection |
| BUCK | Not used | Not used | Configured |
| Ship mode | Not used | Not used | Configured |
| Battery NTC | Not used | Not used | Configured |
| V
TERM | 4.1 V | 4.1 V | 4.2 V |
| ISET | AVSS | VSYS | AVSS |
| D- | AVSS | AVSS | USB |
| D+ | NC | NC | USB |
| ICHG | 4.7 kΩ
1% | 0 Ω
GND | 1.5 kΩ
GND |
| VOUTB | - | - | 2V1 |
Table 23: PCB application configuration

### 8.3.1 Configuration 1

| Designator | Value | Description | Footprint |
|---|---|---|---|
| C1 | 2.2 µF | Capacitor, X5R, 25 V,
±20% | 0603 |
| C2 | 22 µF | Capacitor, X5R, 6.3 V, ±
20% | 0603 |
| J1 | Battery pack | Battery pack | TP 2x1mm TH
_ _ |
| LD1 | L0603R | LED, SMD, 0603, RED | 0603 |
| LD2 | L0603G | LED, SMD, 0603, GREEN | 0603 |
| R1 | 10 K | Resistor, 0.05 W, ±1% | 0201 |
| R ICHG
_ | 4.7 kΩ | Resistor, 0.05 W, ±1% | 0201 |
| U1 | nPM1100-CAAA | Li-ion/Li-poly USB
battery charger with
high efficiency buck
regulator | WLCSP-25 |
Table 24: Configuration 1 reference circuitry

### 8.3.2 Configuration 2

| Designator | Value | Description | Footprint |
|---|---|---|---|
| C1 | 2.2 µF | Capacitor, X5R, 25 V,
±20% | 0603 |
| C2 | 22 µF | Capacitor, X5R, 6.3 V,
±20% | 0603 |
| J1 | Battery pack | Battery pack | TP 2x1mm TH
_ _ |
| LD1 | L0603R | LED, SMD, 0603, RED | 0603 |
| LD2 | L0603G | LED, SMD, 0603, GREEN | 0603 |
| R1 | 10 K | Resistor, 0.05 W, ±1% | 0201 |
| U1 | nPM1100-CAAA | Li-ion/Li-poly USB
battery charger with
a high efficiency buck
regulator | WLCSP-25 |
Table 25: Configuration 2 reference circuitry

### 8.3.3 Configuration 3

| Designator | Value | Description | Footprint |
|---|---|---|---|
| C1 | 2.2 µF | Capacitor, X5R, 25 V,
±20% | 0603 |
| C2, C3, C4 | 10 µF | Capacitor, X5R, 6.3 V,
±20% | 0603 |
| J1 | Battery pack | Battery pack with NTC | TP 3x1mm TH
_ _ |
| L1 | 2.2 µH | Inductor ±20% | 0806 |
| LD1, LD3 | L0603R | LED, SMD, 0603, RED | 0603 |
| LD2 | L0603G | LED, SMD, 0603, GREEN | 0603 |
| R3 | 1 K | Resistor, 0.05 W, ±1% | 0201 |
| R ICHG
_ | 1K5 | Resistor, 0.05 W, ±1% | 0201 |
| U1 | nPM1100-CAAA | Li-ion/Li-poly USB
battery charger with
a high efficiency buck
regulator | WLCSP-25 |
Table 26: Configuration 3 reference circuitry

### 8.3.4 PCB guidelines

A well designed PCB is necessary to achieve good performance. A poor layout can lead to loss in
performance or functionality.
To ensure functionality, it is essential to follow the schematics and layout references closely.
A PCB with a minimum of two layers, including a ground plane, is recommended for optimal performance.
The DC supply voltage should be decoupled with high performance capacitors as close as possible to the
supply pins. See the reference schematics Schematic nPM1100 WLCSP25 for recommended decoupling
capacitor values.
Long power supply lines on the PCB should be avoided. All device grounds, VDD connections, and VDD
bypass capacitors must be connected as close as possible to the device.

### 8.3.5 PCB layout example

The PCB layout shown here is a reference layout for the WLCSP25 package.
For all available reference layouts, see the Reference Layout section on the Downloads tab for nPM1100
on www.nordicsemi.com.

Note:  No components in the bottom layer.

## Ordering information

This chapter contains information on IC marking, ordering codes, and container sizes.

## 9.1 IC marking

The nPM1100 PMIC package is marked as shown in the following figure.
| N | P | M | 1 | 1 | 0 | 0 |
|---|---|---|---|---|---|---|
| <P | P> | <V | V> | <H> | <P> |  |
| <Y | Y> | <W | W> | <L | L> |  |

## 9.2 Box labels

The following figures define the box labels used for the nPM1100.

## 9.3 Order code

The following tables define the nPM1100 order codes and definitions.
| n | P | M | 1 | 1 | 0 | 0 | - | <P | P> | <V | V> | - | <C | C> |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|

| Abbreviation | Definition and implemented codes |
|---|---|
| N11/nPM11 | nPM11 series product |
| 00 | Part code |
| <PP> | Package variant code |
| <VV> | Function variant code |
| <H><P><F> | Build code
H - Hardware version code
P - Production configuration code (production site, etc.)
F - Firmware version code (only visible on shipping container label) |
| <YY><WW><LL> | Tracking code
YY - Year code
WW - Assembly week number
LL - Wafer lot code |
| <CC> | Container code |
| eX | 2nd Level Interconnect Symbol where value of X is based on J-STD-609 |
Table 27: Abbreviations

## 9.4 Code ranges and values

The following tables define the nPM1100 code ranges and values.
| <PP> | Package | Size (mm) | Pin/Ball count | Pitch (mm) |
|---|---|---|---|---|
| CA | WLCSP | 2.075x2.075 | 25 | 0.4 |
Table 28: Package variant codes
Table 29: Function variant codes
| <H> | Description |
|---|---|
| [A . . Z] | Hardware version/revision identifier (incremental) |
Table 30: Hardware version codes

| <P> | Description |
|---|---|
| [0 . . 9] | Production device identifier (incremental) |
| [A . . Z] | Engineering device identifier (incremental) |
Table 31: Production configuration codes
| <F> | Description |
|---|---|
| [A . . N, P . . Z] | Version of preprogrammed firmware |
| [0] | Delivered without preprogrammed firmware |
Table 32: Production version codes
| <YY> | Description |
|---|---|
| [16 . . 99] | Production year: 2016 to 2099 |
Table 33: Year codes
| <WW> | Description |
|---|---|
| [1 . . 52] | Week of production |
Table 34: Week codes
| <LL> | Description |
|---|---|
| [AA . . ZZ] | Wafer production lot identifier |
Table 35: Lot codes
| <CC> | Description |
|---|---|
| R7 | 7" Reel |
| R | 13" Reel |
Table 36: Container codes

## 9.5 Product options

The following tables define the nPM1100 product options.

| Order code | MOQ1 | Comment |
|---|---|---|
| nPM1100-CAAA-R | MoQ 7000 pcs | Discontinued |
| nPM1100-CAAA-R7 | MoQ 1500 pcs |  |
| nPM1100-CAAA-E-R | MoQ 7000 pcs | Availability to be announced |
| nPM1100-CAAA-E-R7 | MoQ 1500 pcs |  |
Table 37: nPM1100 order codes
| Order code | Description |
|---|---|
| nPM1100-EK | Evaluation kit |
Table 38: Development tools order code

## 10 Legal notices

By using this documentation you agree to our terms and conditions of use. Nordic Semiconductor may
change these terms and conditions at any time without notice.

### Liability disclaimer

Nordic Semiconductor ASA reserves the right to make changes without further notice to the product to
improve reliability, function, or design. Nordic Semiconductor ASA does not assume any liability arising out
of the application or use of any product or circuits described herein.
Nordic Semiconductor ASA does not give any representations or warranties, expressed or implied, as to
the accuracy or completeness of such information and shall have no liability for the consequences of use
of such information. If there are any discrepancies, ambiguities or conflicts in Nordic Semiconductor’s
documentation, the Product Specification prevails.
Nordic Semiconductor ASA reserves the right to make corrections, enhancements, and other changes to
this document without notice.
Customer represents that, with respect to its applications, it has all the necessary expertise to create
and implement safeguards that anticipate dangerous consequences of failures, monitor failures and
their consequences, and lessen the likelihood of failures that might cause harm, and to take appropriate
remedial actions.
Nordic Semiconductor ASA assumes no liability for applications assistance or the design of customers’
products. Customers are solely responsible for the design, validation, and testing of its applications as well
as for compliance with all legal, regulatory, and safety-related requirements concerning its applications.
Nordic Semiconductor ASA’s products are not designed for use in life-critical medical equipment,
support appliances, devices, or systems where malfunction of Nordic Semiconductor ASA’s products can
reasonably be expected to result in personal injury. Customer may not use any Nordic Semiconductor
ASA’s products in life-critical medical equipment unless adequate design and operating safeguards by
customer’s authorized officers have been made. Customer agrees that prior to using or distributing
any life-critical medical equipment that include Nordic Semiconductor ASA’s products, customer will
thoroughly test such systems and the functionality of such products as used in such systems.
Customer will fully indemnify Nordic Semiconductor ASA and its representatives against any damages,
costs, losses, and/or liabilities arising out of customer’s non-compliance with this section.

### RoHS and REACH statement

Refer to  for complete hazardous substance reports, material composition reports, and latest version of
Nordic’s RoHS and REACH statements.

### Trademarks

All trademarks, service marks, trade names, product names, and logos appearing in this documentation
are the property of their respective owners.

### Copyright notice

©  Nordic Semiconductor ASA. All rights are reserved. Reproduction in whole or in part is prohibited
without the prior written permission of the copyright holder.
