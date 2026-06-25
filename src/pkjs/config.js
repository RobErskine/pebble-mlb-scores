// Clay configuration form (opened from the Pebble phone app).
// Only one setting: an optional favorite team that floats to the top of the
// game list. The value is the MLB Stats API team id (as a string); 'none' = off.
// index.js reads this and sorts; it is never sent to the watch.
var TEAM_OPTIONS = [
  { label: 'None', value: 'none' },
  { label: 'Arizona Diamondbacks', value: '109' },
  { label: 'Atlanta Braves', value: '144' },
  { label: 'Baltimore Orioles', value: '110' },
  { label: 'Boston Red Sox', value: '111' },
  { label: 'Chicago Cubs', value: '112' },
  { label: 'Chicago White Sox', value: '145' },
  { label: 'Cincinnati Reds', value: '113' },
  { label: 'Cleveland Guardians', value: '114' },
  { label: 'Colorado Rockies', value: '115' },
  { label: 'Detroit Tigers', value: '116' },
  { label: 'Houston Astros', value: '117' },
  { label: 'Kansas City Royals', value: '118' },
  { label: 'Los Angeles Angels', value: '108' },
  { label: 'Los Angeles Dodgers', value: '119' },
  { label: 'Miami Marlins', value: '146' },
  { label: 'Milwaukee Brewers', value: '158' },
  { label: 'Minnesota Twins', value: '142' },
  { label: 'New York Mets', value: '121' },
  { label: 'New York Yankees', value: '147' },
  { label: 'Oakland Athletics', value: '133' },
  { label: 'Philadelphia Phillies', value: '143' },
  { label: 'Pittsburgh Pirates', value: '134' },
  { label: 'San Diego Padres', value: '135' },
  { label: 'San Francisco Giants', value: '137' },
  { label: 'Seattle Mariners', value: '136' },
  { label: 'St. Louis Cardinals', value: '138' },
  { label: 'Tampa Bay Rays', value: '139' },
  { label: 'Texas Rangers', value: '140' },
  { label: 'Toronto Blue Jays', value: '141' },
  { label: 'Washington Nationals', value: '120' },
];

module.exports = [
  { type: 'heading', defaultValue: 'MLB Scores' },
  {
    type: 'text',
    defaultValue: 'Browse today\'s games on your watch. Pick a favorite team ' +
      'to keep its game pinned to the top of the list.',
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Favorite team' },
      {
        type: 'select', messageKey: 'FAVORITE_TEAM', label: 'Pin to top',
        defaultValue: 'none', options: TEAM_OPTIONS,
      },
    ],
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Live updates' },
      {
        type: 'text',
        defaultValue: 'How often a live game refreshes while you\'re watching it. ' +
          'Faster uses a little more phone battery.',
      },
      {
        type: 'select', messageKey: 'REFRESH_SECS', label: 'Refresh every',
        defaultValue: '15',
        options: [
          { label: '10 seconds', value: '10' },
          { label: '15 seconds', value: '15' },
          { label: '30 seconds', value: '30' },
          { label: '60 seconds', value: '60' },
        ],
      },
    ],
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Display' },
      {
        type: 'toggle', messageKey: 'SHOW_TIME', label: 'Show time on game screen',
        defaultValue: false,
      },
    ],
  },
  { type: 'submit', defaultValue: 'Save' },
];
