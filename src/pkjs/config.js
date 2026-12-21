module.exports = [
  {
    type: 'heading',
    defaultValue: 'Contrail'
  },
  {
    type: 'text',
    defaultValue: 'Shows your Flighty trips on your watch, with live gates, delays and timeline pins.'
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Flighty calendar' },
      {
        type: 'text',
        defaultValue:
          '1. In Flighty, open Settings, then Calendar Export, and send your flights to a calendar used only for flights, such as a new iCloud calendar called Flights.<br>' +
          '2. In the iPhone Calendar app, tap Calendars, tap the info button next to Flights, turn on Public Calendar and copy the link.<br>' +
          '3. Paste the link below. Anyone with the link can see these flights, so keep it to yourself.'
      },
      {
        type: 'input',
        messageKey: 'ICS_URL',
        label: 'Calendar link',
        attributes: { placeholder: 'webcal://p01-caldav.icloud.com/published/2/...', type: 'url' }
      },
      {
        type: 'input',
        messageKey: 'EXTRA_FLIGHTS',
        label: 'Extra flights (optional)',
        description: 'Flights that aren\'t in Flighty, separated by commas. Needs a live data key.',
        attributes: { placeholder: 'UA1234 2026-12-22, BA112 2026-12-28' }
      }
    ]
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Live data' },
      {
        type: 'text',
        defaultValue:
          'Gates, delays, baggage claim and aircraft come from FlightAware AeroAPI. Sign up for the free ' +
          'Personal tier at flightaware.com/aeroapi, create a key and paste it here. Contrail stops at $4.50 ' +
          'of queries a month, inside FlightAware\'s $5 free credit. Without a key you\'ll see Flighty\'s scheduled times only.'
      },
      {
        type: 'input',
        messageKey: 'API_KEY',
        label: 'FlightAware AeroAPI key',
        attributes: { placeholder: 'Paste your key', autocapitalize: 'off', autocorrect: 'off' }
      },
      {
        type: 'input',
        messageKey: 'ADB_KEY',
        label: 'AeroDataBox key (optional)',
        description: 'FlightAware only sees flights 2 days ahead. With a free AeroDataBox key from ' +
          'rapidapi.com/aedbx-aedbx/api/aerodatabox, flights further out get their terminal, aircraft ' +
          'and destination weather early. Contrail keeps within its free 400 units a month.',
        attributes: { placeholder: 'Paste your RapidAPI key', autocapitalize: 'off', autocorrect: 'off' }
      },
      {
        type: 'select',
        messageKey: 'UNITS',
        label: 'Distance',
        defaultValue: 'mi',
        options: [
          { label: 'Miles', value: 'mi' },
          { label: 'Kilometres', value: 'km' }
        ]
      }
    ]
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Timeline' },
      {
        type: 'toggle',
        messageKey: 'TIMELINE_ON',
        label: 'Add flights to the timeline',
        defaultValue: true
      },
      {
        type: 'slider',
        messageKey: 'LEAVE_MIN',
        label: 'Leave-for-airport reminder',
        description: 'Minutes before departure',
        defaultValue: 120,
        min: 45,
        max: 240,
        step: 15
      }
    ]
  },
  {
    type: 'section',
    items: [
      {
        type: 'toggle',
        messageKey: 'DEMO',
        label: 'Show demo flights',
        description: 'Sample flights for trying the app. Turn off once your calendar is set up.',
        defaultValue: false
      },
      {
        type: 'toggle',
        messageKey: 'UNHIDE',
        label: 'Show hidden flights again',
        description: 'Brings back flights you hid from the watch.',
        defaultValue: false
      }
    ]
  },
  {
    type: 'submit',
    defaultValue: 'Save'
  }
];
