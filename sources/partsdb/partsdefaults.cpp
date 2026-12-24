/*
	Copyright 2026 The FaseCAD Team
	This file is part of FaseCAD.

	FaseCAD is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	FaseCAD is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with FaseCAD.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "partsdefaults.h"

#include "partcategories.h"
#include "partsdatabase.h"
#include "partsdbsymbols.h"
#include "partsmanagerdialog.h"
#include "partssymbolfiles.h"
#include "terminalparts.h"
#include "../cabinet/cabinetstep.h"
#include "../cabinet/dxfreader.h"
#include "../qetapp.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QImage>
#include <QLocale>
#include <QPainter>
#include <QFile>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QSettings>
#include <QTranslator>
#include <QTemporaryDir>

namespace
{
	struct Default {const char *icon; const char *name;};

	const Default categories[] = {
		{"cable", QT_TRANSLATE_NOOP("PartsDefaults", "Cables")},
		{"signal_conditioner", QT_TRANSLATE_NOOP("PartsDefaults", "Signal conditioners")},
		{"signal_tower", QT_TRANSLATE_NOOP("PartsDefaults", "Signal towers")},
		{"terminal_block", QT_TRANSLATE_NOOP("PartsDefaults", "Terminal blocks")},
		{"din_rail", QT_TRANSLATE_NOOP("PartsDefaults", "Wire ducts and DIN rails")},
		{"fan", QT_TRANSLATE_NOOP("PartsDefaults", "Climate control")},
		{"connector", QT_TRANSLATE_NOOP("PartsDefaults", "Connectors")},
		{"contactor", QT_TRANSLATE_NOOP("PartsDefaults", "Contactors")},
		{"rcd", QT_TRANSLATE_NOOP("PartsDefaults", "Residual current devices")},
		{"busbar", QT_TRANSLATE_NOOP("PartsDefaults", "Busbars and distribution")},
		{"enclosure", QT_TRANSLATE_NOOP("PartsDefaults", "Enclosures and accessories")},
		{"power_supply", QT_TRANSLATE_NOOP("PartsDefaults", "Power supplies")},
		{"fuse", QT_TRANSLATE_NOOP("PartsDefaults", "Fuses and fuse holders")},
		{"motor_protector", QT_TRANSLATE_NOOP("PartsDefaults", "Motor protection switches")},
		{"tools", QT_TRANSLATE_NOOP("PartsDefaults", "Tools")},
		{"hydraulics", QT_TRANSLATE_NOOP("PartsDefaults", "Hydraulics")},
		{"hmi", QT_TRANSLATE_NOOP("PartsDefaults", "HMI and panels")},
		{"lighting", QT_TRANSLATE_NOOP("PartsDefaults", "Lighting and sockets")},
		{"circuit_breaker", QT_TRANSLATE_NOOP("PartsDefaults", "Circuit breakers")},
		{"ferrule", QT_TRANSLATE_NOOP("PartsDefaults", "Wiring material")},
		{"motor", QT_TRANSLATE_NOOP("PartsDefaults", "Motors")},
		{"pneumatics", QT_TRANSLATE_NOOP("PartsDefaults", "Pneumatics")},
		{"other", QT_TRANSLATE_NOOP("PartsDefaults", "Others")},
		{"plc", QT_TRANSLATE_NOOP("PartsDefaults", "PLC")},
		{"pilot_light", QT_TRANSLATE_NOOP("PartsDefaults", "Push buttons and pilot lights")},
		{"network", QT_TRANSLATE_NOOP("PartsDefaults", "Industrial networks")},
		{"relay", QT_TRANSLATE_NOOP("PartsDefaults", "Relays")},
		{"disconnector", QT_TRANSLATE_NOOP("PartsDefaults", "Disconnectors")},
		{"sensor", QT_TRANSLATE_NOOP("PartsDefaults", "Sensors")},
		{"drive", QT_TRANSLATE_NOOP("PartsDefaults", "Drives and starters")},
	};

		/// The subcategories of the circuit breakers (icon, name)
	const Default breaker_poles[] = {
		{"circuit_breaker_1p", QT_TRANSLATE_NOOP("PartsDefaults", "1 Pole")},
		{"circuit_breaker_2p", QT_TRANSLATE_NOOP("PartsDefaults", "2 Poles")},
		{"circuit_breaker_3p", QT_TRANSLATE_NOOP("PartsDefaults", "3 Poles")},
		{"circuit_breaker_1pn", QT_TRANSLATE_NOOP("PartsDefaults", "1P + N")},
	};

		/// The subcategories of the PLC (Brandon, 2026-12-18)
	const Default plc_kinds[] = {
		{"plc_cpu", QT_TRANSLATE_NOOP("PartsDefaults", "CPU")},
		{"plc_di", QT_TRANSLATE_NOOP("PartsDefaults", "Digital inputs")},
		{"plc_dq", QT_TRANSLATE_NOOP("PartsDefaults", "Digital outputs")},
		{"plc_ai", QT_TRANSLATE_NOOP("PartsDefaults", "Analog inputs")},
		{"plc_aq", QT_TRANSLATE_NOOP("PartsDefaults", "Analog outputs")},
		{"plc_other", QT_TRANSLATE_NOOP("PartsDefaults", "Others")},
	};

		/// The subcategories of the sensors (Brandon, 2026-12-22)
	const Default sensor_kinds[] = {
		{"sensor_inductive", QT_TRANSLATE_NOOP("PartsDefaults", "Inductive sensors")},
		{"sensor_capacitive", QT_TRANSLATE_NOOP("PartsDefaults", "Capacitive sensors")},
		{"sensor_photo", QT_TRANSLATE_NOOP("PartsDefaults", "Photoelectric sensors")},
		{"sensor_magnetic", QT_TRANSLATE_NOOP("PartsDefaults", "Magnetic cylinder sensors")},
		{"sensor_limit", QT_TRANSLATE_NOOP("PartsDefaults", "Limit switches")},
		{"sensor_temperature", QT_TRANSLATE_NOOP("PartsDefaults", "Temperature sensors")},
		{"sensor_pressure", QT_TRANSLATE_NOOP("PartsDefaults", "Pressure sensors")},
		{"sensor_level", QT_TRANSLATE_NOOP("PartsDefaults", "Level sensors")},
		{"sensor_flow", QT_TRANSLATE_NOOP("PartsDefaults", "Flow sensors")},
		{"sensor_encoder", QT_TRANSLATE_NOOP("PartsDefaults", "Encoders")},
		{"sensor_other", QT_TRANSLATE_NOOP("PartsDefaults", "Others")},
	};

		/// The categories of the terminal blocks of several levels
		/// (Brandon, 2026-12-14), each found by its icon
	const Default terminal_levels[] = {
		{"terminal_block_2l", QT_TRANSLATE_NOOP("PartsDefaults", "2-level terminal blocks")},
		{"terminal_block_3l", QT_TRANSLATE_NOOP("PartsDefaults", "3-level terminal blocks")},
		{"terminal_block_4l", QT_TRANSLATE_NOOP("PartsDefaults", "4-level terminal blocks")},
	};

		/// The colours a terminal block comes in: the order number ends
		/// with the code
	struct TerminalColour {const char *code; const char *name; QRgb body;};
	const TerminalColour terminal_colours[] = {
		//The grey of the terminal colours (FaseTerminal::colorChoices())
		{"GY", QT_TRANSLATE_NOOP("PartsDefaults", "Grey"), qRgb(0x9e, 0x9e, 0x9e)},
		{"BU", QT_TRANSLATE_NOOP("PartsDefaults", "Blue"), qRgb(45, 95, 175)},
		{"GNYE", QT_TRANSLATE_NOOP("PartsDefaults", "Green-yellow"), qRgb(60, 150, 70)},
		{"RD", QT_TRANSLATE_NOOP("PartsDefaults", "Red"), qRgb(200, 45, 40)},
		{"BK", QT_TRANSLATE_NOOP("PartsDefaults", "Black"), qRgb(45, 45, 45)},
		{"BG", QT_TRANSLATE_NOOP("PartsDefaults", "Beige"), qRgb(0xd4, 0xb6, 0x90)},
	};

		/// The sections of the terminal blocks of one level: generic
		/// round sizes, mm
	struct TerminalSection {const char *order; double section; const char *current;
						   double width, height, depth;};
	const TerminalSection terminal_sections[] = {
			//The depths of the models drawn (2026-12-14)
		{"2.5", 2.5, "24 A", 5.2, 45, 35.25},
		{"4", 4, "32 A", 6.2, 48, 35.25},
		{"6", 6, "41 A", 8.2, 52, 42.2},
		{"10", 10, "57 A", 10.2, 56, 49.55},
		{"16", 16, "76 A", 12.2, 62, 52},
	};

		/// A generic example part: no maker's data, round sizes
	struct Example
	{
		const char *icon;		///< its category, by the icon
		const char *order;		///< after "EX-"
		const char *description;
		const char *model;
		const char *voltage;
		const char *current;
		const char *code;		///< IEC 81346-2 letters
		const char *symbols;	///< under the IEC folder, | between
		double width, height, depth;
		const char *data;		///< technical data, "name=value|..."
		int cores;
		const char *section;
	};

#define EX_DESC(text) QT_TRANSLATE_NOOP("PartsDefaults", text)
	const Example examples[] = {
		{"circuit_breaker_1p", "MCB-1P-C16", EX_DESC("Circuit breaker 1P, C curve, 16 A"), "MCB 1P C16", "230/400 VAC", "16 A", "FCB",
		 "04_proteccion/interruptor_automatico_1p", 18, 90, 70, "Poles=1|Curve=C|Breaking capacity=6 kA", 0, ""},
		{"circuit_breaker_2p", "MCB-2P-C16", EX_DESC("Circuit breaker 2P, C curve, 16 A"), "MCB 2P C16", "230/400 VAC", "16 A", "FCB",
		 "04_proteccion/interruptor_automatico_2p", 36, 90, 70, "Poles=2|Curve=C|Breaking capacity=6 kA", 0, ""},
		{"circuit_breaker_3p", "MCB-3P-C25", EX_DESC("Circuit breaker 3P, C curve, 25 A"), "MCB 3P C25", "400 VAC", "25 A", "FCB",
		 "04_proteccion/interruptor_automatico_3p", 54, 90, 70, "Poles=3|Curve=C|Breaking capacity=6 kA", 0, ""},
		{"circuit_breaker_1pn", "MCB-1PN-C10", EX_DESC("Circuit breaker 1P+N, C curve, 10 A"), "MCB 1P+N C10", "230 VAC", "10 A", "FCB",
		 "04_proteccion/interruptor_automatico_2p", 18, 90, 70, "Poles=1P+N|Curve=C|Breaking capacity=4.5 kA", 0, ""},
		{"rcd", "RCD-2P-40-30", EX_DESC("Residual current device 2P, 40 A, 30 mA, type A"), "RCD 2P 40A 30mA", "230 VAC", "40 A", "FBA",
		 "04_proteccion/interruptor_diferencial_2p", 36, 90, 70, "Poles=2|Sensitivity=30 mA|Type=A", 0, ""},
		{"rcd", "RCD-4P-40-300", EX_DESC("Residual current device 4P, 40 A, 300 mA, type A"), "RCD 4P 40A 300mA", "400 VAC", "40 A", "FBA",
		 "04_proteccion/interruptor_diferencial_4p", 72, 90, 70, "Poles=4|Sensitivity=300 mA|Type=A", 0, ""},
		{"motor_protector", "MPCB-2.5-4", EX_DESC("Motor protection circuit breaker 3P, 2.5 to 4 A"), "MPCB 2.5-4A", "400 VAC", "4 A", "FCB",
		 "04_proteccion/guardamotor_3p", 45, 90, 80, "Poles=3|Setting range=2.5 - 4 A", 0, ""},
		{"motor_protector", "MPCB-6-10", EX_DESC("Motor protection circuit breaker 3P, 6 to 10 A"), "MPCB 6-10A", "400 VAC", "10 A", "FCB",
		 "04_proteccion/guardamotor_3p", 45, 90, 80, "Poles=3|Setting range=6 - 10 A", 0, ""},
		{"contactor", "CT-9-24DC", EX_DESC("Contactor 3P, 9 A (AC-3), coil 24 VDC, 1 NO auxiliary"), "CT 9A 24VDC", "24 VDC", "9 A", "QAC",
		 "03_contactores/contactor_3p|02_bobinas/bobina", 45, 82, 80, "Poles=3|Coil voltage=24 VDC|Auxiliary contacts=1 NO", 0, ""},
		{"contactor", "CT-18-230AC", EX_DESC("Contactor 3P, 18 A (AC-3), coil 230 VAC, 1 NO auxiliary"), "CT 18A 230VAC", "230 VAC", "18 A", "QAC",
		 "03_contactores/contactor_3p|02_bobinas/bobina", 45, 82, 85, "Poles=3|Coil voltage=230 VAC|Auxiliary contacts=1 NO", 0, ""},
		{"relay", "RL-2CO-24DC", EX_DESC("Interface relay, 2 changeover contacts, 24 VDC"), "RL 2CO 24VDC", "24 VDC", "8 A", "KFA",
		 "02_bobinas/bobina|01_contactos/contacto_conmutado|01_contactos/contacto_conmutado", 16, 90, 75, "Contacts=2 CO|Coil voltage=24 VDC", 0, ""},
		{"relay", "SSR-24DC-10", EX_DESC("Solid state relay, control 24 VDC, load 230 VAC 10 A"), "SSR 10A", "24 VDC", "10 A", "KFA",
		 "02_bobinas/bobina|01_contactos/contacto_na", 18, 90, 100, "Control=24 VDC|Load=230 VAC 10 A", 0, ""},
		{"fuse", "FH-1038-1P", EX_DESC("Fuse holder 10 x 38, 1 pole, 32 A"), "FH 10x38 1P", "690 VAC", "32 A", "FCA",
		 "04_proteccion/fusible_seccionador_1p", 18, 90, 60, "Fuse size=10 x 38|Poles=1", 0, ""},
		{"fuse", "FU-1038-2", EX_DESC("Fuse 10 x 38, gG, 2 A"), "FU 10x38 gG 2A", "500 VAC", "2 A", "FCA",
		 "04_proteccion/fusible", 10, 38, 10, "Fuse size=10 x 38|Class=gG", 0, ""},
		{"disconnector", "SW-3P-40", EX_DESC("Switch disconnector 3P, 40 A"), "SW 3P 40A", "400 VAC", "40 A", "QBA",
		 "05_seccionamiento/interruptor_seccionador_3p", 54, 90, 70, "Poles=3", 0, ""},
		{"power_supply", "PS-24-5", EX_DESC("Power supply 24 VDC, 5 A, DIN rail"), "PS 24V 5A", "100-240 VAC / 24 VDC", "5 A", "TCB",
		 "09_transformadores/fuente_alimentacion_ca_cc", 40, 125, 115, "Output=24 VDC 5 A|Power=120 W", 0, ""},
		{"power_supply", "PS-24-10", EX_DESC("Power supply 24 VDC, 10 A, DIN rail"), "PS 24V 10A", "100-240 VAC / 24 VDC", "10 A", "TCB",
		 "09_transformadores/fuente_alimentacion_ca_cc", 60, 125, 125, "Output=24 VDC 10 A|Power=240 W", 0, ""},
		{"terminal_block", "TB-2.5", EX_DESC("Feed-through terminal block, 2.5 mm²"), "TB 2.5", "800 V", "24 A", "XDA",
		 "", 5.2, 45, 40, "Connection=Screw|Section=0.2 - 2.5 mm²", 0, "2,5 mm²"},
		{"terminal_block", "TB-2.5-PE", EX_DESC("Protective earth terminal block, 2.5 mm²"), "TB 2.5 PE", "", "", "XDA",
		 "", 5.2, 45, 40, "Connection=Screw|Section=0.2 - 2.5 mm²", 0, "2,5 mm²"},
		{"terminal_block", "TB-2.5-2L", EX_DESC("Double-level terminal block, 2.5 mm²"), "TB 2.5 2L", "500 V", "24 A", "XDA",
		 "", 5.2, 60, 55, "Connection=Screw|Levels=2|Section=0.2 - 2.5 mm²", 0, "2,5 mm²"},
		{"cable", "CB-3G1.5", EX_DESC("Power cable 3G1.5 mm², 300/500 V"), "3G1.5", "300/500 V", "", "",
		 "", 0, 0, 0, "Outer diameter=8 mm", 3, "1,5 mm²"},
		{"cable", "CB-5G2.5", EX_DESC("Power cable 5G2.5 mm², 0.6/1 kV"), "5G2.5", "0.6/1 kV", "", "",
		 "", 0, 0, 0, "Outer diameter=12 mm", 5, "2,5 mm²"},
		{"cable", "CB-4X0.75-SH", EX_DESC("Shielded control cable 4 x 0.75 mm²"), "4x0.75 SH", "300/500 V", "", "",
		 "", 0, 0, 0, "Outer diameter=7 mm|Shield=Copper braid", 4, "0,75 mm²"},
		{"din_rail", "DIN-35-1000", EX_DESC("DIN rail 35 x 7.5 mm, 1 m"), "DIN 35x7.5", "", "", "",
		 "", 1000, 35, 7.5, "", 0, ""},
		{"din_rail", "DUCT-40-60", EX_DESC("Wire duct 40 x 60 mm, 2 m"), "DUCT 40x60", "", "", "",
		 "", 40, 2000, 60, "", 0, ""},
		{"enclosure", "ENC-600x800x250", EX_DESC("Example enclosure, 600 x 800 x 250 mm"), "ENC 600x800x250", "", "", "",
		 "", 600, 800, 250, "Protection=IP66", 0, ""},
		{"busbar", "BB-20x5", EX_DESC("Copper busbar 20 x 5 mm, 1 m"), "CU 20x5", "", "250 A", "",
		 "", 1000, 20, 5, "Material=Copper", 0, ""},
		{"busbar", "DB-4P-125", EX_DESC("Distribution block 4 poles, 125 A"), "DB 4P 125A", "690 VAC", "125 A", "",
		 "", 108, 90, 70, "Poles=4", 0, ""},
		{"plc", "PLC-CPU-14-10", EX_DESC("PLC CPU, 14 digital inputs, 10 digital outputs, 24 VDC"), "CPU 14DI/10DO", "24 VDC", "", "KEB",
		 "", 110, 100, 75, "Digital inputs=14|Digital outputs=10|Network=Ethernet", 0, ""},
		{"plc", "PLC-DI16", EX_DESC("PLC module, 16 digital inputs, 24 VDC"), "DI16", "24 VDC", "", "KEB",
		 "", 45, 100, 75, "Digital inputs=16", 0, ""},
		{"hmi", "HMI-7", EX_DESC("Touch panel 7 inch"), "HMI 7\"", "24 VDC", "", "PFA",
		 "", 214, 158, 45, "Screen=7 inch|Network=Ethernet", 0, ""},
		{"pilot_light", "PB-NO-GN", EX_DESC("Push button 22 mm, green, 1 NO"), "PB 22 GN", "", "", "SFB",
		 "06_mando/pulsador_na", 30, 30, 45, "Diameter=22 mm|Contacts=1 NO", 0, ""},
		{"pilot_light", "ES-NC", EX_DESC("Emergency stop 22 mm, 1 NC"), "ES 22 NC", "", "", "SFB",
		 "06_mando/parada_emergencia", 40, 40, 60, "Diameter=22 mm|Contacts=1 NC", 0, ""},
		{"pilot_light", "SS-2P-NO", EX_DESC("Selector switch 22 mm, 2 positions, 1 NO"), "SS 22 2P", "", "", "SFB",
		 "06_mando/selector_2_posiciones_na", 30, 30, 45, "Diameter=22 mm|Positions=2|Contacts=1 NO", 0, ""},
		{"pilot_light", "PL-24-GN", EX_DESC("Pilot light 22 mm, LED, green, 24 V"), "PL 22 GN", "24 VAC/DC", "", "PGB",
		 "10_senalizacion_medida/piloto_senalizacion", 30, 30, 45, "Diameter=22 mm|Light=LED", 0, ""},
		{"signal_tower", "ST-3-24", EX_DESC("Signal tower, 3 colours, 24 V"), "ST 3C", "24 VDC", "", "PGB",
		 "10_senalizacion_medida/piloto_senalizacion|10_senalizacion_medida/piloto_senalizacion|10_senalizacion_medida/piloto_senalizacion",
		 60, 250, 60, "Colours=Red, amber, green", 0, ""},
		{"sensor_inductive", "SN-IND-M18", EX_DESC("Inductive sensor M18, PNP, NO, 8 mm"), "IND M18 PNP", "10-30 VDC", "", "BGA",
		 "07_sensores/detector_proximidad_na", 18, 60, 18, "Output=PNP NO|Range=8 mm", 0, ""},
		{"sensor_photo", "SN-PHOTO", EX_DESC("Photoelectric sensor, PNP, NO, 2 m"), "PHOTO PNP", "10-30 VDC", "", "BGA",
		 "07_sensores/detector_proximidad_na", 20, 50, 30, "Output=PNP NO|Range=2 m", 0, ""},
		{"sensor_inductive", "SN-IND-M12", EX_DESC("Inductive sensor M12, PNP, NO, 4 mm"), "IND M12 PNP", "10-30 VDC", "", "BGA",
		 "07_sensores/detector_proximidad_na", 12, 60, 12, "Output=PNP NO|Range=4 mm", 0, ""},
		{"sensor_capacitive", "SN-CAP-M18", EX_DESC("Capacitive sensor M18, PNP, NO, 8 mm"), "CAP M18 PNP", "10-30 VDC", "", "BGA",
		 "07_sensores/detector_proximidad_na", 18, 70, 18, "Output=PNP NO|Range=8 mm", 0, ""},
		{"sensor_photo", "SN-PHOTO-RR", EX_DESC("Retro-reflective photoelectric sensor, PNP, 5 m"), "PHOTO RR PNP", "10-30 VDC", "", "BGA",
		 "07_sensores/detector_proximidad_na", 20, 50, 30, "Output=PNP NO|Range=5 m", 0, ""},
		{"sensor_magnetic", "SN-MAG-T", EX_DESC("Magnetic cylinder sensor for T-slot, PNP, NO"), "MAG T-SLOT", "10-30 VDC", "", "BGA",
		 "07_sensores/detector_proximidad_na", 3, 30, 5, "Output=PNP NO|Mounting=T-slot", 0, ""},
		{"sensor_limit", "SN-LS-ROLL", EX_DESC("Limit switch with roller lever, 1 NO + 1 NC"), "LS ROLLER", "10-30 VDC", "", "BGA",
		 "07_sensores/final_de_carrera_na", 30, 65, 35, "Contacts=1 NO + 1 NC|Actuator=Roller lever", 0, ""},
		{"sensor_temperature", "SN-TEMP-PT100", EX_DESC("Temperature switch with PT100 probe, 0 to 100 °C"), "TEMP PT100", "10-30 VDC", "", "BGA",
		 "07_sensores/termostato_na", 45, 90, 60, "Range=0 - 100 °C|Probe=PT100", 0, ""},
		{"sensor_pressure", "SN-PRES-10", EX_DESC("Pressure switch 0 to 10 bar, 1 NO"), "PRES 10 bar", "10-30 VDC", "", "BGA",
		 "07_sensores/presostato_na", 40, 90, 40, "Range=0 - 10 bar", 0, ""},
		{"sensor_level", "SN-LVL-FLOAT", EX_DESC("Float level switch, 1 NO"), "LEVEL FLOAT", "10-30 VDC", "", "BGA",
		 "07_sensores/interruptor_nivel_na", 30, 80, 30, "Contacts=1 NO", 0, ""},
		{"sensor_flow", "SN-FLOW-1", EX_DESC("Flow switch for liquids, 1 NO"), "FLOW SWITCH", "10-30 VDC", "", "BGA",
		 "07_sensores/flujostato_na", 50, 90, 50, "Contacts=1 NO|Medium=Liquids", 0, ""},
		{"sensor_encoder", "SN-ENC-1024", EX_DESC("Incremental encoder, 1024 pulses, push-pull"), "ENC 1024", "10-30 VDC", "", "BGA",
		 "07_sensores/encoder", 58, 60, 58, "Resolution=1024 ppr|Output=Push-pull", 0, ""},
		{"drive", "VFD-0.75", EX_DESC("Frequency inverter 0.75 kW, 230 VAC"), "VFD 0.75kW", "230 VAC", "4.2 A", "TBB",
		 "", 72, 142, 120, "Power=0.75 kW", 0, ""},
		{"drive", "SS-4", EX_DESC("Soft starter 4 kW, 400 VAC"), "SS 4kW", "400 VAC", "9 A", "TBB",
		 "", 45, 125, 110, "Power=4 kW", 0, ""},
		{"motor", "MOT-0.75-4P", EX_DESC("Three-phase motor 0.75 kW, 4 poles"), "MOT 0.75kW", "230/400 VAC", "1.9 A", "MAA",
		 "08_maquinas/motor_trifasico", 140, 200, 250, "Power=0.75 kW|Speed=1400 rpm", 0, ""},
		{"network", "NET-SW-5", EX_DESC("Unmanaged Ethernet switch, 5 ports"), "SW 5P", "24 VDC", "", "",
		 "", 30, 100, 80, "Ports=5", 0, ""},
		{"signal_conditioner", "SC-4-20", EX_DESC("Signal converter 0-10 V to 4-20 mA"), "SC 4-20mA", "24 VDC", "", "",
		 "", 12.5, 100, 115, "Input=0-10 V|Output=4-20 mA", 0, ""},
		{"fan", "FAN-230", EX_DESC("Filter fan 230 VAC, 120 x 120 mm"), "FAN 120", "230 VAC", "", "",
		 "08_maquinas/motor_monofasico", 150, 150, 70, "Air flow=55 m³/h", 0, ""},
		{"fan", "TH-NC", EX_DESC("Thermostat, 1 NC contact"), "TH NC", "250 VAC", "10 A", "BTA",
		 "07_sensores/termostato_nc", 17.5, 67, 38, "Range=0 - 60 °C", 0, ""},
		{"lighting", "LMP-LED", EX_DESC("Cabinet LED lamp 230 VAC"), "LAMP LED", "230 VAC", "", "",
		 "", 350, 40, 30, "", 0, ""},
		{"lighting", "SOCK-DIN", EX_DESC("Socket outlet for DIN rail"), "SOCKET DIN", "230 VAC", "16 A", "",
		 "11_conexiones/conector_clavija_base", 45, 90, 60, "", 0, ""},
		{"pneumatics", "VLV-52-24", EX_DESC("Solenoid valve 5/2, 24 VDC"), "VALVE 5/2", "24 VDC", "", "",
		 "02_bobinas/bobina", 20, 100, 50, "Ports=5/2", 0, ""},
		{"hydraulics", "VLV-43-24", EX_DESC("Solenoid valve 4/3, 24 VDC"), "VALVE 4/3", "24 VDC", "", "",
		 "02_bobinas/bobina|02_bobinas/bobina", 50, 220, 90, "Ports=4/3", 0, ""},
	};
#undef EX_DESC

	QString tr(const char *text)
	{
		return QCoreApplication::translate("PartsDefaults", text);
	}

		/// The colour of the body of an example part, by its category
	QColor bodyColor(const QString &icon)
	{
		if (icon == QLatin1String("plc") || icon == QLatin1String("hmi")
				|| icon == QLatin1String("network") || icon == QLatin1String("drive"))
			return QColor(70, 74, 80);
		if (icon == QLatin1String("busbar")) return QColor(205, 127, 50);
		if (icon == QLatin1String("terminal_block")) return QColor(150, 155, 160);
		if (icon == QLatin1String("motor")) return QColor(80, 110, 150);
		if (icon == QLatin1String("pneumatics") || icon == QLatin1String("hydraulics"))
			return QColor(60, 60, 60);
		if (icon == QLatin1String("din_rail")) return QColor(190, 192, 195);
		return QColor(232, 233, 228);
	}

		/// The front of an example part, mm, y down from its top: its
		/// outline first, then a few lines of its face
	QList<QRectF> frontOf(const Example &each)
	{
		const QRectF body(0, 0, each.width, each.height);
		QList<QRectF> shapes{body};
		const QString icon = QLatin1String(each.icon);
		const bool din = each.width <= 110 && each.height >= 80 && each.height <= 145
				&& icon != QLatin1String("plc") && icon != QLatin1String("hmi");
		if (din) {
				//A device on a DIN rail: its front face and a lever or a
				//window in the middle
			shapes << QRectF(2, each.height * 0.3, each.width - 4, each.height * 0.4);
			const qreal lever = qMin<qreal>(8, each.width / 3);
			shapes << QRectF((each.width - lever) / 2, each.height * 0.4, lever, each.height * 0.2);
		} else if (icon == QLatin1String("hmi")) {
			shapes << body.adjusted(15, 15, -15, -15);
		} else if (icon == QLatin1String("plc")) {
			shapes << QRectF(4, 6, each.width - 8, each.height * 0.25)
				   << QRectF(4, each.height - 6 - each.height * 0.25, each.width - 8, each.height * 0.25);
		} else if (each.width >= 20 && each.height >= 20) {
			shapes << body.adjusted(each.width * 0.15, each.height * 0.15,
									-each.width * 0.15, -each.height * 0.15);
		}
		return shapes;
	}

		/// @p shapes as a DXF of lines, y up as a drawing has it
	QByteArray dxfOf(const QList<QRectF> &shapes, qreal height)
	{
		QByteArray dxf("0\nSECTION\n2\nENTITIES\n");
		auto line = [&dxf, height](const QPointF &a, const QPointF &b) {
			dxf += "0\nLINE\n8\n0\n10\n" + QByteArray::number(a.x()) + "\n20\n"
					+ QByteArray::number(height - a.y()) + "\n30\n0\n11\n"
					+ QByteArray::number(b.x()) + "\n21\n" + QByteArray::number(height - b.y())
					+ "\n31\n0\n";
		};
		for (const QRectF &rect : shapes) {
			line(rect.topLeft(), rect.topRight());
			line(rect.topRight(), rect.bottomRight());
			line(rect.bottomRight(), rect.bottomLeft());
			line(rect.bottomLeft(), rect.topLeft());
		}
		dxf += "0\nENDSEC\n0\nEOF\n";
		return dxf;
	}

		/// A picture of the front of @p each, as a PNG, its model written
		/// on it when there is room
	QByteArray pictureOf(const Example &each, const QList<QRectF> &shapes,
						 const QColor &colour = QColor())
	{
		const qreal side = 256;
		const qreal scale = side / qMax(each.width, each.height);
		const QSize size(qMax(16, qRound(each.width * scale)) + 8, qMax(16, qRound(each.height * scale)) + 8);
		QImage image(size, QImage::Format_ARGB32);
		image.fill(Qt::transparent);
		QPainter painter(&image);
		painter.setRenderHint(QPainter::Antialiasing);
		painter.translate(4, 4);
		painter.scale(scale, scale);
		const QColor body = colour.isValid() ? colour : bodyColor(QLatin1String(each.icon));
		QPen pen(body.darker(170));
		pen.setCosmetic(true);
		pen.setWidthF(1.5);
		painter.setPen(pen);
		for (int i = 0 ; i < shapes.size() ; ++i) {
			painter.setBrush(i == 0 ? body : (i == 1 ? body.lighter(110) : body.darker(130)));
			painter.drawRect(shapes.at(i));
		}
		painter.resetTransform();
		const QRect text(4, 4, size.width() - 8, size.height() - 8);
		QFont font = painter.font();
		font.setPixelSize(qBound(8, qMin(text.width(), text.height()) / 8, 22));
		painter.setFont(font);
		painter.setPen(body.lightness() < 128 ? Qt::white : Qt::black);
		if (QFontMetrics(font).horizontalAdvance(QString::fromUtf8(each.model)) < text.width() - 4)
			painter.drawText(text.adjusted(0, 4, 0, 0), Qt::AlignHCenter | Qt::AlignTop,
							 QString::fromUtf8(each.model));
		painter.end();
		QByteArray png;
		QBuffer buffer(&png);
		buffer.open(QIODevice::WriteOnly);
		image.save(&buffer, "PNG");
		return png;
	}

		/// The files drawn for an example part (Brandon, 2026-12-12), in
		/// the resources under :/parts-examples/, which take the place of
		/// the ones the program makes: its picture, its DXF, its model
	QByteArray drawnFile(const Example &each, const char *suffix)
	{
		static const struct {const char *order; const char *base;} drawn[] = {
			{"MCB-1P-C16", "generic_1p"},
			{"MCB-2P-C16", "generic_2p"},
			{"MCB-1PN-C10", "generic_2p"},
			{"MCB-3P-C25", "generic_3p"},
		};
		for (const auto &one : drawn) {
			if (qstrcmp(one.order, each.order) != 0) continue;
			QFile file(QStringLiteral(":/parts-examples/%1.%2")
					   .arg(QLatin1String(one.base), QLatin1String(suffix)));
			return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
		}
		return QByteArray();
	}

		/// A box of the size of @p each, as a STEP model; empty when it
		/// cannot be made
	QByteArray modelOf(const Example &each, const QColor &colour = QColor())
	{
		if (!CabinetStep::available()) return QByteArray();
		Cabinet3d::Solid solid;
		solid.kind = Cabinet3d::Solid::Kind::Device;
		solid.name = QString::fromUtf8(each.model);
		solid.min = QVector3D(0, 0, 0);
		solid.max = QVector3D(each.width, each.height, each.depth);
		solid.color = colour.isValid() ? colour : bodyColor(QLatin1String(each.icon));
		QTemporaryDir folder;
		const QString path = folder.filePath(QStringLiteral("model.stp"));
		if (!folder.isValid() || !CabinetStep::write({solid}, path)) return QByteArray();
		QFile file(path);
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
	}

		/// The front of a terminal block of @p levels levels, mm, y down:
		/// its outline, a screw for each level at each end and the strip
		/// its marker goes in
	QList<QRectF> terminalFront(double width, double height, int levels)
	{
		QList<QRectF> shapes{QRectF(0, 0, width, height)};
		const double screw = width * 0.6;
		for (int level = 0 ; level < levels ; ++level) {
			const double from_end = 3 + level * (screw + 2);
			shapes << QRectF((width - screw) / 2, from_end, screw, screw)
				   << QRectF((width - screw) / 2, height - from_end - screw, screw, screw);
		}
		shapes << QRectF(width * 0.15, height * 0.45, width * 0.7, height * 0.1);
		return shapes;
	}

		/// The drawing and the models drawn for a terminal block of one
		/// level (Brandon, 2026-12-14), in the resources under
		/// :/parts-examples/terminals/: one DXF for each section, a STEP
		/// for each colour of it; empty when there are none
	struct DrawnTerminal {
		QByteArray dxf;
		QByteArray step;
		QPainterPath path;
		QString base;
	};
	DrawnTerminal drawnTerminal(const QString &order)
	{
		DrawnTerminal drawn;
			//EX-TB-2.5-BU: tb-2.5.dxf and tb-2.5-bu.step; EX-TB-END:
			//tb-end.dxf and tb-end.step
		QStringList parts = order.mid(3).toLower().split(QLatin1Char('-'));
		if (parts.size() == 2) parts << QString();
		if (parts.size() != 3) return drawn;
		const QString folder = QStringLiteral(":/parts-examples/terminals/");
		QFile dxf(folder + parts.at(0) + QLatin1Char('-') + parts.at(1) + QStringLiteral(".dxf"));
		if (!dxf.open(QIODevice::ReadOnly)) return drawn;
		const DxfReader::Result read = DxfReader::read(dxf.readAll());
		dxf.seek(0);
		if (!read.ok) return drawn;
		drawn.dxf = dxf.readAll();
		drawn.path = read.path.translated(-read.path.boundingRect().topLeft());
		drawn.base = parts.at(0) + QLatin1Char('-') + parts.at(1);
		if (parts.last().isEmpty()) parts.removeLast();
		QFile step(folder + parts.join(QLatin1Char('-')) + QStringLiteral(".step"));
		if (step.open(QIODevice::ReadOnly)) drawn.step = step.readAll();
		return drawn;
	}

		/// A picture of the drawing @p path in @p colour, as a PNG
	QByteArray pictureOfDrawing(const QPainterPath &path, const QColor &colour)
	{
		const QRectF bounds = path.boundingRect();
		const qreal scale = 256 / qMax<qreal>(1, qMax(bounds.width(), bounds.height()));
		QImage image(QSize(qMax(16, qRound(bounds.width() * scale)) + 8,
						   qMax(16, qRound(bounds.height() * scale)) + 8), QImage::Format_ARGB32);
		image.fill(Qt::transparent);
		QPainter painter(&image);
		painter.setRenderHint(QPainter::Antialiasing);
		painter.translate(4, 4);
		painter.scale(scale, scale);
		painter.translate(-bounds.topLeft());
		painter.fillRect(bounds, colour);
		QPen pen(colour.darker(170));
		pen.setCosmetic(true);
		pen.setWidthF(1.2);
		painter.setPen(pen);
		painter.setBrush(Qt::NoBrush);
		painter.drawPath(path);
		painter.end();
		QByteArray png;
		QBuffer buffer(&png);
		buffer.open(QIODevice::WriteOnly);
		image.save(&buffer, "PNG");
		return png;
	}

		/// The files of the terminal block @p order: its drawing and its
		/// model where they were drawn, otherwise made of its measures
	void putTerminalFiles(PartsDatabase &database, qint64 id, const QString &order,
						  const QString &model, double width, double height,
						  double depth, int levels, const QColor &colour,
						  bool picture = true, bool drawing = true, bool with_model = true)
	{
		const DrawnTerminal drawn = drawnTerminal(order);
		const QString own = order.toLower().mid(3);
		if (!drawn.dxf.isEmpty()) {
			if (picture)
				database.addFile(id, PartFileKind::Image, own + QStringLiteral(".png"),
								 pictureOfDrawing(drawn.path, colour));
			if (drawing)
				database.addFile(id, PartFileKind::Dxf, drawn.base + QStringLiteral(".dxf"), drawn.dxf);
			picture = drawing = false;
		}
		if (with_model && !drawn.step.isEmpty()) {
			const qint64 file = database.addFile(id, PartFileKind::Step, own + QStringLiteral(".step"), drawn.step);
			if (file > 0) database.setStepPose(file, PartsDefaults::terminalPose());
			with_model = false;
		}
		if (!picture && !drawing && !with_model) return;

		const QByteArray order_utf8 = order.toUtf8();
		const QByteArray model_utf8 = model.toUtf8();
		const Example each{"terminal_block", order_utf8.constData(), "", model_utf8.constData(),
						   "", "", "XDA", "", width, height, depth, "", 0, ""};
		const QList<QRectF> shapes = levels > 0
				? terminalFront(width, height, levels)
				: QList<QRectF>{QRectF(0, 0, width, height),
								QRectF(width * 0.25, height * 0.2, width * 0.5, height * 0.6)};
		const QString name = QStringLiteral("example-") + own;
		if (picture)
			database.addFile(id, PartFileKind::Image, name + QStringLiteral(".png"),
							 pictureOf(each, shapes, colour));
		if (drawing)
			database.addFile(id, PartFileKind::Dxf, name + QStringLiteral(".dxf"),
							 dxfOf(shapes, height));
		const QByteArray step = with_model ? modelOf(each, colour) : QByteArray();
		if (!step.isEmpty())
		{
			const qint64 file = database.addFile(id, PartFileKind::Step, name + QStringLiteral(".stp"), step);
			if (file > 0) database.setStepPose(file, PartsDefaults::terminalPose());
		}
	}

		/// One generic terminal block, its picture, DXF and model in
		/// @p colour, unless @p database has its order number already
	void addTerminal(PartsDatabase &database, const QString &category,
					 const QString &order, const QString &description,
					 const QString &model, const QString &voltage,
					 const QString &current, double width, double height,
					 double depth, int levels, const QString &section,
					 const QList<QPair<QString, QString>> &data,
					 const QColor &colour)
	{
		Part part;
		part.manufacturer = QStringLiteral("FaseCAD");
		part.order_number = order;
		if (database.findPart(part.manufacturer, part.order_number) > 0) return;
		part.description = description;
		part.model = model;
		part.voltage = voltage;
		part.current = current;
		part.code_letter = QStringLiteral("XDA");
		part.category = category;
			//The measures of its drawing, where it was drawn
		const DrawnTerminal drawn = drawnTerminal(order);
		if (!drawn.dxf.isEmpty()) {
			width = drawn.path.boundingRect().width();
			height = drawn.path.boundingRect().height();
		}
		part.width = width;
		part.height = height;
		part.depth = depth;
		part.technical_data = data;
		part.section = section;
		const qint64 id = database.addPart(part);
		if (id <= 0) return;

		putTerminalFiles(database, id, order, model, width, height, depth, levels, colour);
	}

		/// An enclosure open at the front and its mounting plate, inset
		/// by 50 mm, as a STEP model; @p plate the node of the plate
	QByteArray enclosureModel(float w, float h, float d, QString *plate)
	{
		if (!CabinetStep::available()) return QByteArray();
		const float t = 2;
		auto box = [](const QString &name, const QVector3D &min, const QVector3D &max, const QColor &color) {
			Cabinet3d::Solid solid;
			solid.kind = Cabinet3d::Solid::Kind::Device;
			solid.name = name;
			solid.min = min;
			solid.max = max;
			solid.color = color;
			return solid;
		};
		const QColor grey(197, 199, 196);
		const QString plate_name = QStringLiteral("Mounting plate");
		const QList<Cabinet3d::Solid> solids = {
			box(QStringLiteral("Rear"), {0, 0, 0}, {w, h, t}, grey),
			box(QStringLiteral("Left side"), {0, 0, t}, {t, h, d}, grey),
			box(QStringLiteral("Right side"), {w - t, 0, t}, {w, h, d}, grey),
			box(QStringLiteral("Bottom"), {t, 0, t}, {w - t, t, d}, grey),
			box(QStringLiteral("Top"), {t, h - t, t}, {w - t, h, d}, grey),
			box(plate_name, {50, 50, 25}, {w - 50, h - 50, 28}, QColor(222, 224, 226))};
		QTemporaryDir folder;
		const QString path = folder.filePath(QStringLiteral("enclosure.stp"));
		if (!folder.isValid() || !CabinetStep::write(solids, path)) return QByteArray();
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly)) return QByteArray();
		const QByteArray step = file.readAll();
		const CabinetStep::Model model = CabinetStep::read(step);
		for (const CabinetStep::Node &node : model.nodes)
			if (node.name == plate_name && plate) *plate = node.id;
		return step;
	}

		/// The category with the icon @p icon, the one the user renamed too
	QString categoryWith(const PartsDatabase &database, const QByteArray &icon)
	{
		for (const PartCategory &category : database.categoryList())
			if (!icon.isEmpty() && category.icon == icon) return category.name;
		return QString();
	}
}

bool PartsDefaults::isBuiltinCategory(const PartsDatabase &database, const QString &path)
{
	QByteArray icon;
	for (const PartCategory &category : database.categoryList())
		if (category.name == path) icon = category.icon;
	if (icon.isEmpty()) return false;
	QStringList ids;
	for (const Default &each : categories) ids << QLatin1String(each.icon);
	for (const Default &each : breaker_poles) ids << QLatin1String(each.icon);
	for (const Default &each : plc_kinds) ids << QLatin1String(each.icon);
	for (const Default &each : sensor_kinds) ids << QLatin1String(each.icon);
	for (const Default &each : terminal_levels) ids << QLatin1String(each.icon);
	for (const TerminalSection &size : terminal_sections)
		ids << QStringLiteral("terminal_block_s")
			   + QString::fromLatin1(size.order).replace(QLatin1Char('.'), QLatin1Char('_'));
	for (const QString &id : std::as_const(ids))
		if (PartCategoryIcons::builtinData(id) == icon) return true;
	return false;
}

namespace
{
	void putSectionIcons(PartsDatabase &database);

}

void PartsDefaults::atStart()
{
	PartsDatabase::setDisplayLanguage(QETApp::langFromSetting());
	QSettings settings;
	if (!settings.contains(QStringLiteral("parts-database/enabled")))
		PartsDatabase::setEnabled(true);
	if (!PartsDatabase::isEnabled()) return;
	PartsDatabase database;
	if (!database.open(PartsDatabase::path())) return;
	bool changed = false;
	if (database.metaValue(QStringLiteral("default_categories")).isEmpty()) {
		addCategories(database);
		database.setMetaValue(QStringLiteral("default_categories"), QStringLiteral("1"));
		changed = true;
	}
	if (database.metaValue(QStringLiteral("example_enclosure")).isEmpty() && addEnclosure(database)) {
		database.setMetaValue(QStringLiteral("example_enclosure"), QStringLiteral("1"));
		changed = true;
	}
		//Added once: what the user removes stays removed
	if (database.metaValue(QStringLiteral("default_subcategories")).isEmpty()) {
		addSubcategories(database);
		database.setMetaValue(QStringLiteral("default_subcategories"), QStringLiteral("1"));
		changed = true;
	}
	if (database.metaValue(QStringLiteral("plc_subcategories")).isEmpty()) {
		addPlcKinds(database);
		database.setMetaValue(QStringLiteral("plc_subcategories"), QStringLiteral("1"));
		changed = true;
	}
	if (database.metaValue(QStringLiteral("sensor_subcategories_2")).isEmpty()) {
		addSensorKinds(database);
		database.setMetaValue(QStringLiteral("sensor_subcategories_2"), QStringLiteral("1"));
		changed = true;
	}
		//The subcategories made before their names were translated
		//(Brandon, 2026-12-22): in the language of FaseCAD
	if (database.metaValue(QStringLiteral("translated_subcategories_2")).isEmpty()) {
		translateSubcategories(database);
		database.setMetaValue(QStringLiteral("translated_subcategories_2"), QStringLiteral("1"));
		changed = true;
	}
		//An example of each kind of sensor (Brandon, 2026-12-22)
	if (database.metaValue(QStringLiteral("sensor_examples")).isEmpty()) {
		addExampleParts(database, QStringLiteral("sensor_"));
		database.setMetaValue(QStringLiteral("sensor_examples"), QStringLiteral("1"));
		changed = true;
	}
	if (database.metaValue(QStringLiteral("example_parts")).isEmpty()) {
		addExampleParts(database);
		database.setMetaValue(QStringLiteral("example_parts"), QStringLiteral("1"));
		changed = true;
	}
		//The terminal blocks by section and colour, and of several
		//levels (Brandon, 2026-12-14)
	if (database.metaValue(QStringLiteral("default_terminal_blocks")).isEmpty()) {
		addTerminalBlocks(database);
		database.setMetaValue(QStringLiteral("default_terminal_blocks"), QStringLiteral("1"));
		changed = true;
	}
		//The terminal blocks drawn (Brandon, 2026-12-14): in place of
		//those made of their measures, and the colours they had not
	if (database.metaValue(QStringLiteral("drawn_terminal_blocks")).isEmpty()) {
		updateTerminalBlocks(database);
		database.setMetaValue(QStringLiteral("drawn_terminal_blocks"), QStringLiteral("1"));
		changed = true;
	}
		//Their models 5 mm into the plate, where no pose was set
	if (database.metaValue(QStringLiteral("terminal_block_pose")).isEmpty()) {
		poseTerminalBlocks(database);
		database.setMetaValue(QStringLiteral("terminal_block_pose"), QStringLiteral("1"));
		changed = true;
	}
		//The terminal blocks of several levels: 2.5 mm² and grey only,
		//under the 2.5 mm² (Brandon, 2026-12-16)
	if (database.metaValue(QStringLiteral("level_terminal_blocks_2_5")).isEmpty()) {
		moveLevelTerminalBlocks(database);
		database.setMetaValue(QStringLiteral("level_terminal_blocks_2_5"), QStringLiteral("1"));
		changed = true;
	}
		//Each symbol linked from the collection, copied into the part
		//(Brandon, 2026-12-17): editing it changes only that part
		//The sections of the terminal blocks with their icons
	if (database.metaValue(QStringLiteral("terminal_section_icons")).isEmpty()) {
		putSectionIcons(database);
		database.setMetaValue(QStringLiteral("terminal_section_icons"), QStringLiteral("1"));
		changed = true;
	}
	if (database.metaValue(QStringLiteral("copied_linked_symbols")).isEmpty()) {
		PartsDbSymbols::copyLinked(database, &PartsSymbolFiles::read);
		database.setMetaValue(QStringLiteral("copied_linked_symbols"), QStringLiteral("1"));
		changed = true;
	}
		//Again for the subcategories, which had none (2026-12-24); not
		//done until the files of the languages are there
	if (database.metaValue(QStringLiteral("default_category_texts_2")).isEmpty()) {
		if (translateCategories(database, QETApp::languagesPath()))
			database.setMetaValue(QStringLiteral("default_category_texts_2"), QStringLiteral("1"));
		changed = true;
	}
	if (changed) emit PartsDatabaseChanges::instance()->changed();
}

void PartsDefaults::addCategories(PartsDatabase &database)
{
	for (const Default &each : categories)
	{
		const QByteArray icon = PartCategoryIcons::builtinData(QLatin1String(each.icon));
		if (!categoryWith(database, icon).isEmpty()) continue;
		const QString name = tr(each.name);
			//One of that name is there: only its icon is missing
		database.addCategory(name);
		for (const PartCategory &category : database.categoryList())
			if (category.name.compare(name, Qt::CaseInsensitive) == 0 && category.icon.isEmpty())
				database.setCategoryIcon(category.name, icon);
	}
}

void PartsDefaults::addSubcategories(PartsDatabase &database)
{
	const QString parent = categoryWith(database, PartCategoryIcons::builtinData(QStringLiteral("circuit_breaker")));
	if (parent.isEmpty()) return;
	for (const Default &each : breaker_poles)
	{
		const QByteArray icon = PartCategoryIcons::builtinData(QLatin1String(each.icon));
		if (icon.isEmpty() || !categoryWith(database, icon).isEmpty()) continue;
		const QString name = PartCategoryPath::join({parent, tr(each.name)});
		database.addCategory(name);
		database.setCategoryIcon(name, icon);
	}
}

void PartsDefaults::addPlcKinds(PartsDatabase &database)
{
	const QString parent = categoryWith(database, PartCategoryIcons::builtinData(QStringLiteral("plc")));
	if (parent.isEmpty()) return;
	for (const Default &each : plc_kinds)
	{
		const QByteArray icon = PartCategoryIcons::builtinData(QLatin1String(each.icon));
		if (icon.isEmpty() || !categoryWith(database, icon).isEmpty()) continue;
		const QString name = PartCategoryPath::join({parent, tr(each.name)});
		database.addCategory(name);
		database.setCategoryIcon(name, icon);
	}
}

void PartsDefaults::addSensorKinds(PartsDatabase &database)
{
	const QString parent = categoryWith(database, PartCategoryIcons::builtinData(QStringLiteral("sensor")));
	if (parent.isEmpty()) return;
	for (const Default &each : sensor_kinds)
	{
		const QByteArray icon = PartCategoryIcons::builtinData(QLatin1String(each.icon));
		if (icon.isEmpty() || !categoryWith(database, icon).isEmpty()) continue;
		const QString name = PartCategoryPath::join({parent, tr(each.name)});
		database.addCategory(name);
		database.setCategoryIcon(name, icon);
	}
}

void PartsDefaults::translateSubcategories(PartsDatabase &database)
{
	QList<Default> all(std::begin(breaker_poles), std::end(breaker_poles));
	for (const Default &each : plc_kinds) all << each;
	for (const Default &each : sensor_kinds) all << each;
	for (const Default &each : std::as_const(all))
	{
		const QString english = QString::fromLatin1(each.name);
		const QString translated = tr(each.name);
		if (translated == english) continue;
		const QString path = categoryWith(database, PartCategoryIcons::builtinData(QLatin1String(each.icon)));
			//Only the name it was given: one the user changed stays
		if (path.isEmpty() || PartCategoryPath::leaf(path) != english) continue;
		const QString parent = PartCategoryPath::parent(path);
		database.renameCategory(path, parent.isEmpty() ? translated
							: PartCategoryPath::join({parent, translated}));
	}
}

void PartsDefaults::addExampleParts(PartsDatabase &database, const QString &only)
{
	const QString manufacturer = QStringLiteral("FaseCAD");
	const QString folder = QStringLiteral("common://10_electric/05_iec_60617_cuadros/");
	for (const Example &each : examples)
	{
		Part part;
		part.manufacturer = manufacturer;
		if (!only.isEmpty() && !QLatin1String(each.icon).startsWith(only)) continue;
		part.order_number = QStringLiteral("EX-") + QLatin1String(each.order);
		if (database.findPart(part.manufacturer, part.order_number) > 0) continue;
		part.description = tr(each.description);
		part.model = QString::fromUtf8(each.model);
		part.voltage = QString::fromUtf8(each.voltage);
		part.current = QString::fromUtf8(each.current);
		part.code_letter = QString::fromUtf8(each.code);
		part.category = categoryWith(database, PartCategoryIcons::builtinData(QLatin1String(each.icon)));
			//A sensor without its kind among the categories: the sensors
		if (part.category.isEmpty() && QLatin1String(each.icon).startsWith(QLatin1String("sensor_")))
			part.category = categoryWith(database, PartCategoryIcons::builtinData(QStringLiteral("sensor")));
		for (const QString &symbol : QString::fromUtf8(each.symbols).split(QLatin1Char('|'), Qt::SkipEmptyParts))
			part.symbols << folder + symbol + QStringLiteral(".elmt");
		if (each.width > 0) part.width = each.width;
		if (each.height > 0) part.height = each.height;
		if (each.depth > 0) part.depth = each.depth;
		for (const QString &line : QString::fromUtf8(each.data).split(QLatin1Char('|'), Qt::SkipEmptyParts)) {
			const int equal = line.indexOf(QLatin1Char('='));
			if (equal > 0)
				part.technical_data << qMakePair(
					QCoreApplication::translate("PartsDefaults", line.left(equal).toUtf8().constData()),
					line.mid(equal + 1));
		}
		part.core_count = each.cores;
		part.section = QString::fromUtf8(each.section);
		const qint64 id = database.addPart(part);
		if (id <= 0 || each.width <= 0 || each.height <= 0) continue;

			//Its picture, its front as a DXF and its box in 3D
		const QString name = QStringLiteral("example-") + QString::fromLatin1(each.order).toLower();
		const QList<QRectF> shapes = frontOf(each);
		const QByteArray picture = drawnFile(each, "png");
		database.addFile(id, PartFileKind::Image, name + QStringLiteral(".png"),
						 picture.isEmpty() ? pictureOf(each, shapes) : picture);
		const QByteArray drawing = drawnFile(each, "dxf");
		database.addFile(id, PartFileKind::Dxf, name + QStringLiteral(".dxf"),
						 drawing.isEmpty() ? dxfOf(shapes, each.height) : drawing);
		if (each.depth <= 0) continue;
		const QByteArray drawn_model = drawnFile(each, "step");
		if (!drawn_model.isEmpty()) {
			database.addFile(id, PartFileKind::Step, name + QStringLiteral(".stp"), drawn_model);
			continue;
		}
		if (QLatin1String(each.icon) == QLatin1String("enclosure")) {
			QString plate;
			const QByteArray step = enclosureModel(each.width, each.height, each.depth, &plate);
			const qint64 file = step.isEmpty() ? 0
					: database.addFile(id, PartFileKind::Step, name + QStringLiteral(".stp"), step);
			if (file > 0 && !plate.isEmpty()) database.setStepPlate(file, plate);
		} else {
			const QByteArray step = modelOf(each);
			if (!step.isEmpty())
				database.addFile(id, PartFileKind::Step, name + QStringLiteral(".stp"), step);
		}
	}
}

namespace
{
	QList<QPair<QString, QString>> terminalData(const QString &levels, const QString &section,
												const char *colour)
	{
		QList<QPair<QString, QString>> list;
		list << qMakePair(tr("Colour"), tr(colour));
		list << qMakePair(tr("Connection"), tr("Screw"));
		if (!levels.isEmpty()) list << qMakePair(tr("Levels"), levels);
		list << qMakePair(tr("Section"), section);
		return list;
	}

	QString terminalOrder(const TerminalSection &size, const TerminalColour &colour)
	{
		return QStringLiteral("EX-TB-%1-%2").arg(QLatin1String(size.order), QLatin1String(colour.code));
	}

	QString sectionCategory(const QString &parent, const TerminalSection &size)
	{
		return PartCategoryPath::join({parent, tr("%1 mm²").arg(QLocale().toString(size.section))});
	}

		/// The icon of the subcategory of the terminal blocks of @p size:
		/// its section, "2,5" (Brandon, 2026-12-17)
	QByteArray sectionIcon(const TerminalSection &size)
	{
		return PartCategoryIcons::builtinData(QStringLiteral("terminal_block_s")
				+ QString::fromLatin1(size.order).replace(QLatin1Char('.'), QLatin1Char('_')));
	}

		/// Each subcategory of a section of terminal blocks without an icon
		/// given its own
	void putSectionIcons(PartsDatabase &database)
	{
		const QString parent = categoryWith(database, PartCategoryIcons::builtinData(QStringLiteral("terminal_block")));
		if (parent.isEmpty()) return;
		const QList<PartCategory> categories = database.categoryList();
		for (const TerminalSection &size : terminal_sections)
		{
			const QString name = sectionCategory(parent, size);
			for (const PartCategory &category : categories)
				if (category.name == name && category.icon.isEmpty())
					database.setCategoryIcon(name, sectionIcon(size));
		}
	}

		/// The files of @p order made of its measures replaced by those
		/// drawn for it (Brandon, 2026-12-14); those the user put stay
	void replaceMadeFiles(PartsDatabase &database, qint64 id, const QString &order,
						  double depth, int levels, const QColor &colour)
	{
		const DrawnTerminal drawn = drawnTerminal(order);
		if (drawn.dxf.isEmpty()) return;
			//Only the files made of its measures: those the user put
			//in their place stay
		const QString made = QStringLiteral("example-") + order.toLower().mid(3);
		bool picture = false, drawing = false, model = false;
		for (const PartFile &file : database.files(id))
		{
			if (!file.file_name.startsWith(made + QLatin1Char('.'))) continue;
			if (file.kind == PartFileKind::Step && drawn.step.isEmpty()) continue;
			if (!database.removeFile(file.id)) continue;
			picture = picture || file.kind == PartFileKind::Image;
			drawing = drawing || file.kind == PartFileKind::Dxf;
			model = model || file.kind == PartFileKind::Step;
		}
		if (!picture && !drawing && !model) return;
		std::optional<Part> part = database.part(id);
		if (part && (drawing || (model && !drawn.step.isEmpty()))) {
			if (drawing) {
				part->width = drawn.path.boundingRect().width();
				part->height = drawn.path.boundingRect().height();
			}
			if (model && !drawn.step.isEmpty()) part->depth = depth;
			database.updatePart(*part);
		}
		putTerminalFiles(database, id, order, part ? part->model : QString(),
						 part ? part->width.value_or(0) : 0,
						 part ? part->height.value_or(0) : 0,
						 depth, levels, colour, picture, drawing, model);
	}

		/// The terminal block of one level of @p size in @p colour
	void addOneLevel(PartsDatabase &database, const QString &category,
					 const TerminalSection &size, const TerminalColour &colour)
	{
		const QString shown = QLocale().toString(size.section);
		const QString section = QString::number(size.section).replace(QLatin1Char('.'), QLatin1Char(','))
				+ QStringLiteral(" mm²");
		const bool earth = qstrcmp(colour.code, "GNYE") == 0;
		addTerminal(database, category, terminalOrder(size, colour),
					earth ? tr("Protective earth terminal block, %1 mm²").arg(shown)
						  : tr("Feed-through terminal block, %1 mm², %2").arg(shown, tr(colour.name)),
					QStringLiteral("TB %1 %2").arg(QLatin1String(size.order), QLatin1String(colour.code)),
					earth ? QString() : QStringLiteral("800 V"),
					earth ? QString() : QString::fromLatin1(size.current),
					size.width, size.height, size.depth, 1, section,
					terminalData(QString(), QStringLiteral("0.2 - %1 mm²").arg(shown), colour.name),
					QColor(colour.body));
	}

		/// The depth of the terminal block of @p levels levels, mm
	double levelDepth(int levels)
	{
			//Those of the models drawn (2026-12-16)
		const double depths[] = {45.85, 56.45, 67.05};
		return depths[qBound(2, levels, 4) - 2];
	}

		/// The terminal block of @p levels levels, 2.5 mm², in @p colour
	void addLevels(PartsDatabase &database, const QString &category, int levels,
				   const TerminalColour &colour)
	{
		const QString shown = QLocale().toString(2.5);
		addTerminal(database, category,
					QStringLiteral("EX-TB-%1L-%2").arg(levels).arg(QLatin1String(colour.code)),
					tr("%1-level terminal block, %2 mm², %3").arg(levels).arg(shown, tr(colour.name)),
					QStringLiteral("TB 2.5 %1L %2").arg(levels).arg(QLatin1String(colour.code)),
					QStringLiteral("500 V"), QStringLiteral("24 A"),
					5.2, 45 + 15 * (levels - 1), levelDepth(levels), levels,
					QStringLiteral("2,5 mm²"),
					terminalData(QString::number(levels), QStringLiteral("0.2 - %1 mm²").arg(shown), colour.name),
					QColor(colour.body));
	}

		/// The 2.5 mm² subcategory of the terminal blocks
	QString section25(const QString &parent)
	{
		return sectionCategory(parent, terminal_sections[0]);
	}

		/// The category of the terminal blocks of @p levels levels, made
		/// with its icon under the 2.5 mm² one when there is none
	QString levelCategory(PartsDatabase &database, const QString &parent, int levels)
	{
		const Default &each = terminal_levels[levels - 2];
		const QByteArray icon = PartCategoryIcons::builtinData(QLatin1String(each.icon));
		QString category = categoryWith(database, icon);
		if (category.isEmpty()) {
			category = PartCategoryPath::join({section25(parent), tr(each.name)});
			database.addCategory(category);
			database.setCategoryIcon(category, icon);
		}
		return category;
	}
}

void PartsDefaults::moveLevelTerminalBlocks(PartsDatabase &database)
{
	const QString parent = categoryWith(database, PartCategoryIcons::builtinData(QStringLiteral("terminal_block")));
	if (parent.isEmpty()) return;
	const QString target = section25(parent);

		//The categories of several levels under the 2.5 mm² one, with
		//their parts, icons and names in other languages
	for (int levels = 2 ; levels <= 4 ; ++levels)
	{
		const QByteArray icon = PartCategoryIcons::builtinData(QLatin1String(terminal_levels[levels - 2].icon));
		const QString category = categoryWith(database, icon);
		if (category.isEmpty()
				|| PartCategoryPath::parent(category).compare(target, Qt::CaseInsensitive) == 0)
			continue;
		database.addCategory(target);
		const QMap<QString, QString> texts = database.categoryTexts(category);
		const QString moved = PartCategoryPath::join({target, PartCategoryPath::leaf(category)});
		if (database.renameCategory(category, moved) && !texts.isEmpty())
			database.setCategoryTexts(moved, texts);
	}

		//The blue and green-yellow ones FaseCAD put, as it put them: its
		//texts and measures of then, and only the files it made of them
	for (int levels = 2 ; levels <= 4 ; ++levels)
	{
		for (int c = 1 ; c <= 2 ; ++c)
		{
			const TerminalColour &colour = terminal_colours[c];
			const QString order = QStringLiteral("EX-TB-%1L-%2").arg(levels).arg(QLatin1String(colour.code));
			const qint64 id = database.findPart(QStringLiteral("FaseCAD"), order);
						if (id <= 0) continue;
			const std::optional<Part> part = database.part(id);
			if (!part) continue;
			const QString shown = QLocale().toString(2.5);
			const QStringList texts{
				tr("%1-level terminal block, %2 mm², %3").arg(levels).arg(shown, tr(colour.name)),
				QStringLiteral("%1-level terminal block, %2 mm², %3").arg(levels).arg(shown, QLatin1String(colour.name)),
				QStringLiteral("%1-level terminal block, 2.5 mm², %2").arg(levels).arg(QLatin1String(colour.name))};
			auto near = [](const std::optional<double> &value, double expected) {
				return value && qAbs(*value - expected) < 0.01;
			};
			bool same = texts.contains(part->description)
					&& part->model == QStringLiteral("TB 2.5 %1L %2").arg(levels).arg(QLatin1String(colour.code))
					&& part->voltage == QLatin1String("500 V") && part->current == QLatin1String("24 A")
					&& part->code_letter == QLatin1String("XDA")
					&& part->section == QStringLiteral("2,5 mm²")
					&& near(part->width, 5.2) && near(part->height, 45 + 15 * (levels - 1))
					&& near(part->depth, 40 + 10 * (levels - 1));
			const QString made = QStringLiteral("example-") + order.toLower().mid(3) + QLatin1Char('.');
			for (const PartFile &file : database.files(id))
				same = same && file.file_name.startsWith(made);
						if (same) database.removePart(id);
		}
	}
	TerminalParts::forgetLevelColours();

		//The grey ones get their drawn files in place of those made of
		//their measures; files the user put stay (replaceMadeFiles)
	for (int levels = 2 ; levels <= 4 ; ++levels)
	{
		const QString order = QStringLiteral("EX-TB-%1L-GY").arg(levels);
		const qint64 id = database.findPart(QStringLiteral("FaseCAD"), order);
		if (id > 0)
			replaceMadeFiles(database, id, order, levelDepth(levels), levels,
							 QColor(terminal_colours[0].body));
	}
}

void PartsDefaults::addTerminalBlocks(PartsDatabase &database)
{
	const QString parent = categoryWith(database, PartCategoryIcons::builtinData(QStringLiteral("terminal_block")));
	if (parent.isEmpty()) return;
		//One level: a subcategory for each section, a part for each colour
	for (const TerminalSection &size : terminal_sections)
	{
		const QString category = sectionCategory(parent, size);
		database.addCategory(category);
		database.setCategoryIcon(category, sectionIcon(size));
		for (const TerminalColour &colour : terminal_colours)
			addOneLevel(database, category, size, colour);
	}

		//Several levels: 2.5 mm² and grey only, a subcategory of the
		//2.5 mm² for each (Brandon, 2026-12-16)
	for (int levels = 2 ; levels <= 4 ; ++levels)
	{
		const QString category = levelCategory(database, parent, levels);
		addLevels(database, category, levels, terminal_colours[0]);
	}

		//The end bracket at the start of a row of terminal blocks
	addTerminal(database, parent, QStringLiteral("EX-TB-END"),
				tr("End bracket for terminal blocks on a DIN rail"),
				QStringLiteral("END BRACKET"), QString(), QString(),
				9.5, 45, 36.05, 0, QString(), {}, QColor(70, 74, 80));
}

void PartsDefaults::updateTerminalBlocks(PartsDatabase &database)
{
	const QString parent = categoryWith(database, PartCategoryIcons::builtinData(QStringLiteral("terminal_block")));
	QSet<QString> categories;
	for (const PartCategory &category : database.categoryList())
		categories.insert(category.name);
	for (const TerminalSection &size : terminal_sections)
	{
		for (const TerminalColour &colour : terminal_colours)
		{
			const QString order = terminalOrder(size, colour);
			const qint64 id = database.findPart(QStringLiteral("FaseCAD"), order);
			if (id <= 0) {
					//A colour it had not, where its section still is
				const QString category = sectionCategory(parent, size);
				if (!parent.isEmpty() && categories.contains(category))
					addOneLevel(database, category, size, colour);
				continue;
			}
			replaceMadeFiles(database, id, order, size.depth, 1, QColor(colour.body));
		}
	}
		//The end bracket
	const qint64 bracket = database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-END"));
	if (bracket > 0) replaceMadeFiles(database, bracket, QStringLiteral("EX-TB-END"), 36.05, 0, QColor(70, 74, 80));
}

QString PartsDefaults::terminalPose()
{
		//Its axes as they are, 5 mm into the plate: a terminal block
		//clips over the DIN rail, which goes into its foot (Brandon,
		//2026-12-14)
	return QStringLiteral("1 2 0 0 -5");
}

void PartsDefaults::poseTerminalBlocks(PartsDatabase &database)
{
	for (const Part &part : database.parts())
	{
		if (part.manufacturer != QLatin1String("FaseCAD")
				|| !part.order_number.startsWith(QLatin1String("EX-TB-")))
			continue;
		for (const PartFile &file : database.files(part.id))
			if (file.kind == PartFileKind::Step && database.stepPose(file.id).isEmpty())
				database.setStepPose(file.id, terminalPose());
	}
}

bool PartsDefaults::translateCategories(PartsDatabase &database, const QString &folder)
{
	const QStringList languages{"es", "en", "de", "fr", "it", "pt", "tr", "zh", "ru", "uk", "pl", "cs"};
	QHash<QString, QMap<QString, QString>> found;
	bool any = false;
	for (const QString &language : languages)
	{
		QTranslator translator;
		const bool loaded = translator.load(QStringLiteral("qet_") + language, folder);
		if (!loaded && language != QLatin1String("en")) continue;
		any = any || (loaded && language != QLatin1String("en"));
		QList<Default> all(std::begin(categories), std::end(categories));
		all << terminal_levels[0] << terminal_levels[1] << terminal_levels[2];
		for (const Default &each : breaker_poles) all << each;
		for (const Default &each : plc_kinds) all << each;
		for (const Default &each : sensor_kinds) all << each;
		for (const Default &each : std::as_const(all))
		{
			const QString text = language == QLatin1String("en") ? QString::fromLatin1(each.name)
					: translator.translate("PartsDefaults", each.name);
			const QString category = categoryWith(database, PartCategoryIcons::builtinData(QLatin1String(each.icon)));
			if (!text.isEmpty() && !category.isEmpty()) found[category].insert(language, text);
		}
	}
	for (auto it = found.constBegin() ; it != found.constEnd() ; ++it)
	{
			//What the user translated, or the name itself in its language
		QMap<QString, QString> texts = it.value();
		const QMap<QString, QString> own = database.categoryTexts(it.key());
		for (auto kept = own.constBegin() ; kept != own.constEnd() ; ++kept)
			texts.insert(kept.key(), kept.value());
		database.setCategoryTexts(it.key(), texts);
	}
	return any && !found.isEmpty();
}

bool PartsDefaults::addEnclosure(PartsDatabase &database)
{
	const QString manufacturer = QStringLiteral("FaseCAD");
	const QString order_number = QStringLiteral("EXAMPLE-1000x1000x300");
	if (database.findPart(manufacturer, order_number) > 0) return true;
	if (!CabinetStep::available()) return false;

		//A box of sheet open at the front, and its plate; y up, z out
	const float w = 1000, h = 1000, d = 300, t = 2;
	auto box = [](const QString &name, const QVector3D &min, const QVector3D &max, const QColor &color) {
		Cabinet3d::Solid solid;
		solid.kind = Cabinet3d::Solid::Kind::Device;
		solid.name = name;
		solid.min = min;
		solid.max = max;
		solid.color = color;
		return solid;
	};
	const QColor grey(197, 199, 196);
	const QString plate_name = QStringLiteral("Mounting plate");
	const QList<Cabinet3d::Solid> solids = {
		box(QStringLiteral("Rear"), {0, 0, 0}, {w, h, t}, grey),
		box(QStringLiteral("Left side"), {0, 0, t}, {t, h, d}, grey),
		box(QStringLiteral("Right side"), {w - t, 0, t}, {w, h, d}, grey),
		box(QStringLiteral("Bottom"), {t, 0, t}, {w - t, t, d}, grey),
		box(QStringLiteral("Top"), {t, h - t, t}, {w - t, h, d}, grey),
		box(plate_name, {50, 50, 25}, {w - 50, h - 50, 28}, QColor(222, 224, 226))};
	QTemporaryDir folder;
	const QString path = folder.filePath(QStringLiteral("example-enclosure-1000x1000x300.stp"));
	if (!folder.isValid() || !CabinetStep::write(solids, path)) return false;
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) return false;
	const QByteArray step = file.readAll();
	file.close();
	QString plate;
	const CabinetStep::Model model = CabinetStep::read(step);
	for (const CabinetStep::Node &node : model.nodes)
		if (node.name == plate_name) plate = node.id;
	if (plate.isEmpty()) return false;

	Part part;
	part.manufacturer = manufacturer;
	part.order_number = order_number;
	part.description = tr("Example enclosure, 1000 x 1000 x 300 mm, mounting plate 900 x 900 mm");
	part.category = categoryWith(database, PartCategoryIcons::builtinData(QStringLiteral("enclosure")));
	part.width = w;
	part.height = h;
	part.depth = d;
	const qint64 id = database.addPart(part);
	if (id <= 0) return false;
	const qint64 model_file = database.addFile(id, PartFileKind::Step,
			QStringLiteral("example-enclosure-1000x1000x300.stp"), step);
	return model_file > 0 && database.setStepPlate(model_file, plate);
}
