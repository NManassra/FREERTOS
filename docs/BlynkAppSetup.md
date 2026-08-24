blynk app setup (what we have done) - esp32 led game
Contributor A
Contributor B
================================================
1) we created my template on blynk console
- i opened: blynk console -> developer zone -> templates -> new template
- template name: ESP32 LED Game
- hardware: esp32
- connection type: wi-fi

2) Device credentials and identifiers are intentionally omitted from this public portfolio copy.

3) we created the datastreams (virtual pins)
- we opened: developer zone -> templates -> ESP32 LED Game -> datastreams
- we pressed: new datastream -> virtual pin
- we added these datastreams:

v0
- name: LCD1
- type: virtual pin
- data type: string
- history: disabled

v1
- name: LCD2
- type: virtual pin
- data type: string
- history: disabled

v2
- name: JoyX
- type: virtual pin
- data type: integer
- min: 0
- max: 255
- history: disabled

v3
- name: JoyY
- type: virtual pin
- data type: integer
- min: 0
- max: 255
- history: disabled

4) we built the mobile dashboard (blynk phone app)
- we opened the blynk app on my phone
- we opened my device dashboard
- we entered edit mode and added widgets:

widget 1: joystick
- mode: simple
- x datastream: v2 (JoyX)
- y datastream: v3 (JoyY)
- auto-return: enabled

widget 2: lcd
- mode: simple
- line 1 datastream: v0 (LCD1)
- line 2 datastream: v1 (LCD2)

5) mapping summary (how app is connected to esp32)
- joystick sends values to:
  v2 -> joyx
  v3 -> joyy

- esp32 writes lcd text to:
  v0 -> lcd line 1 text
  v1 -> lcd line 2 text

done


6) Game Flow
Blynk App
  |
  | (V2, V3)
  v
Joystick Task
  |
  v
Event Queue
  |
  v
Control Task
  |        \
  v         v
PWM Task   Buzzer Task
