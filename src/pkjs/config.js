module.exports = [
  {
    "type": "heading",
    "defaultValue": "Pixel Symphony"
  },
  {
    "type": "text",
    "defaultValue": "A symphony every hour: the music from :00 to :49, then the interval and tuning, counting down to the next piece."
  },
  {
    "type": "section",
    "items": [
      { "type": "heading", "defaultValue": "Programme" },
      {
        "type": "select",
        "messageKey": "Season",
        "label": "Season",
        "description": "Which season's repertoire, window and swags. Follow the calendar, or keep one all year.",
        "defaultValue": "0",
        "options": [
          { "label": "Follow the calendar", "value": "0" },
          { "label": "Winter", "value": "1" },
          { "label": "Spring", "value": "2" },
          { "label": "Summer", "value": "3" },
          { "label": "Autumn", "value": "4" }
        ]
      },
      {
        "type": "toggle",
        "messageKey": "Holidays",
        "label": "Holiday concerts",
        "description": "Holiday dressing in the hall and holiday concerts at 12:00, 16:00 and 19:00. Premiere anniversaries play either way.",
        "defaultValue": true
      }
    ]
  },
  {
    "type": "section",
    "items": [
      { "type": "heading", "defaultValue": "Units" },
      {
        "type": "toggle",
        "messageKey": "TempUnit",
        "label": "Use Fahrenheit",
        "description": "Off shows Celsius.",
        "defaultValue": true
      },
      {
        "type": "select",
        "messageKey": "TimeFormat",
        "label": "Time format",
        "defaultValue": "0",
        "options": [
          { "label": "Follow watch setting", "value": "0" },
          { "label": "12-hour", "value": "1" },
          { "label": "24-hour (military)", "value": "2" }
        ]
      }
    ]
  },
  {
    "type": "section",
    "items": [
      { "type": "heading", "defaultValue": "Location" },
      {
        "type": "toggle",
        "messageKey": "UseGPS",
        "label": "Use phone GPS",
        "description": "Off uses the ZIP code below.",
        "defaultValue": true
      },
      {
        "type": "input",
        "messageKey": "ZipCode",
        "label": "ZIP code",
        "defaultValue": "10019",
        "attributes": {
          "placeholder": "10019",
          "type": "text",
          "maxlength": "5"
        }
      }
    ]
  },
  {
    "type": "section",
    "items": [
      { "type": "heading", "defaultValue": "Display" },
      {
        "type": "toggle",
        "messageKey": "ShowBattery",
        "label": "Show battery",
        "defaultValue": true
      },
      {
        "type": "toggle",
        "messageKey": "ShowSunTimes",
        "label": "Show sunrise / sunset",
        "defaultValue": true
      },
      {
        "type": "toggle",
        "messageKey": "ShowWeather",
        "label": "Show temperature",
        "defaultValue": true
      },
      {
        "type": "toggle",
        "messageKey": "CountSeconds",
        "label": "Live countdown",
        "description": "Tick every second during the interval and tuning, the last ten minutes of each hour. Off keeps the count to the minute and uses less battery.",
        "defaultValue": true
      },
      {
        "type": "toggle",
        "messageKey": "AnimateOnTap",
        "label": "Play on a flick of the wrist",
        "description": "Flick your wrist and the orchestra plays for a few seconds: bows, beats and the conductor's baton. Off keeps the hall still.",
        "defaultValue": true
      }
    ]
  },
  {
    "type": "submit",
    "defaultValue": "Save Settings"
  }
];
