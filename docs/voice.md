# Talking to it

BonobOS listens, and Home Assistant answers. Ask what the weather will be, or have it turn off the lights.

## Before you start

1. Add the device in Home Assistant, under Settings > Devices & services. It shows up there by itself.
2. Have at least one assistant in Home Assistant, under Settings > Voice assistants. An assistant is three things
   together: what understands your speech, what thinks of an answer, and the voice that says it.
3. To choose the assistant on the device, let it perform actions: in Home Assistant, open Settings > Devices & services >
   ESPHome, then the options of this device, and turn on "Allow the device to perform Home Assistant actions". You can talk
   to it without this. Settings > Home Assistant on the device says if it is allowed.

## Ask something

- Say a wake word, such as "Okay Nabu", and then what you want.
- Or swipe down from the top and press **Ask**.

Stop talking when you are done, or tap the screen. Tap it again to stop an answer.

## Settings > Home Assistant > Voice

- **The first line** says if it is listening. After you say something, it shows how much that sounded like a wake word, which
  helps when a word doesn't work well for you.
- **Assistant** is who answers. Press it to choose another one. "Preferred" is the one you marked as preferred in Home
  Assistant, so it follows along when you change that.
- **Wake words** are up to three words that make the device listen. Turn off all of them, and it only listens when you
  press Ask.
- **Try it** starts listening right away.

Home Assistant keeps the choice of assistant. Change it on the device's page there, and the device shows it a few seconds
later. The same assistant answers every wake word. Home Assistant lists a second one for this device, but it is not used
yet.

## If something is wrong

| It says | What to do |
|---|---|
| Not connected to Home Assistant | Settings > Home Assistant on the device says why |
| Home Assistant hasn't allowed this yet | Step 3 above. The page notices by itself, within some seconds |
| Home Assistant has no assistant yet | Step 2 above |
| Home Assistant offers no choice of assistant for this device | Look on the device's page there if "Assistant" is turned off |
| Home Assistant didn't take the change | It may have been renamed or removed. The page shows what is true now: choose again |
| Home Assistant doesn't answer | It may be starting, or the Wi-Fi is weak. The device keeps trying |
| The microphone is off | Swipe down from the top and turn it on |

## What it hears

The device finds wake words by itself. Until it hears one, or you press Ask, no sound leaves it. After that, what you say
goes to your Home Assistant. Where it goes from there depends on the assistant: some work only at home, some use a service
on the internet.

To add your own wake word, see [Using it](../README.md#using-it).
