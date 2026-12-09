
1. Sampling & Storage Schedule
- For cave stream hydrology, water levels rarely jump meaningfully in less than 15 minutes unless there is an extreme flash flood.
- take 7–11 readings in RAM, sort them, and save only the single middle value to storage.

| Interval	| Readings per Day	|   Total over 2 Weeks	| Storage Used (CSV text)	| Best For |
Every 5 min	288	4,032	~65 KB	Flashy streams that rise/fall rapidly after rain
Every 15 min (Recommended)	96	1,344	~22 KB	General cave stream monitoring & graphing
Every 30 min	48	672	~11 KB	Slow, steady baseflow streams

• Storage is not a bottleneck: Even at 5-minute intervals, 2 weeks of timestamp + distance data takes less than 100 KB. You can store this directly on the ESP32's built-in flash memory using LittleFS (no SD card module required, which also saves power and eliminates a corrosion point in a damp cave).

2. Maximizing Battery Life for 2 Weeks

To guarantee your ESP32 survives 14+ days in cold cave temperatures (which temporarily lower battery capacity), use Deep Sleep:
• Deep Sleep between readings: In deep sleep, an ESP32 draws ~10–150 µA (depending on the board's voltage regulator), compared to ~40–80 mA while awake. Waking up for 1 second every 15 minutes means the ESP32 is asleep 99.9% of the time.
• Cut power to the ultrasonic sensor: Ultrasonic modules draw 5–15 mA continuously if wired straight to 3.3V/5V. Power the ultrasonic sensor's VCC pin from an ESP32 GPIO pin (if it's a low-current 3.3V module) or switch it with a small MOSFET/transistor so it uses 0 mA while the ESP32 sleeps.
• Disable Wi-Fi & Bluetooth: Never turn on the radio in the cave unless you have a physical button to trigger a data-dump mode when you retrieve it.
• Battery choice: Avoid standard alkaline batteries in cold caves if possible—a LiFePO4 cell (which runs at 3.2V natively and bypasses power-hungry voltage regulators) or a high-capacity 18650 Li-ion pack handles cold temperatures much better and will easily last several weeks.

3. Mounting

Mount the sensor looking straight down at a calm, deeper pool rather than fast, choppy riffles over cobble. Turbulent, frothy water scatters ultrasonic waves and causes missed echoes, whereas a smooth pool surface reflects sound like a mirror.