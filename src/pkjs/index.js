/* Kani Watchface — phone-side data fetcher
 *
 * - Bubble text: latest 子ガニ post title (カニ省 @kani.show) via the
 *   public Bluesky API — no auth, no server needed. 与太話 announcements
 *   share the account but are skipped (issue #11).
 * - Claude usage: JSON at USAGE_URL, expected shape:
 *     { "5h": 38, "week": 38, "fable": 38 }
 *   (values in percent, 0-100). Fetch failures leave the watch showing
 *   its last known values ("--%" before the first success).
 */

var KOGANI_FEED_URL =
  'https://public.api.bsky.app/xrpc/app.bsky.feed.getAuthorFeed' +
  '?actor=kani.show&limit=10&filter=posts_no_replies';

var USAGE_URL =
  'https://gist.githubusercontent.com/taea/a327dbf92943a64fa4efb6e46db98e1f/raw';

var REFRESH_MS = 30 * 60 * 1000; /* 30 min */

function getJSON(url, cb) {
  var xhr = new XMLHttpRequest();
  xhr.onload = function () {
    try {
      cb(null, JSON.parse(xhr.responseText));
    } catch (e) {
      cb(e);
    }
  };
  xhr.onerror = function () { cb(new Error('xhr error ' + url)); };
  xhr.ontimeout = function () { cb(new Error('xhr timeout ' + url)); };
  xhr.timeout = 15000;
  xhr.open('GET', url);
  xhr.send();
}

/* The watch font has no emoji glyphs - anything it can't draw shows up as a
 * blank box, so drop them here rather than shipping them over AppMessage.
 *
 * Every kogani post opens with a crab stamp (U+1F980). Matching it as a plain
 * literal is not enough: the emulator's pkjs stores strings as UCS-2 and
 * truncates astral code points to their low 16 bits, so the crab arrives as
 * U+F980 (a CJK compatibility ideograph that renders as another glyph
 * entirely). We therefore drop, in order: surrogate pairs, stray surrogate
 * halves, the private-use and compatibility blocks astral chars land in when
 * truncated, the BMP symbol/dingbat blocks, and the variation selectors and
 * ZWJ that glue emoji sequences together. All escapes, so no literal emoji
 * sits in the source to be mistaken for something we print. */
var EMOJI =
  /[\uD800-\uDBFF][\uDC00-\uDFFF]|[\uD800-\uDFFF\uE000-\uFAFF\uFFFD\u2600-\u27BF\u2B00-\u2BFF\uFE0E\uFE0F\u200D]/g;

function stripEmoji(s) {
  return s.replace(EMOJI, '').replace(/\s+/g, ' ').replace(/^ | $/g, '');
}

/* "📝 カニの与太話" announcements are posted from the same account but
 * aren't kogani's own words - the watch only shows 子ガニのつぶやき. */
var YOTA_HEADER = 'カニの与太話';

function postTitle(text) {
  var lines = text.split('\n');
  var first = stripEmoji(lines[0]);
  /* bokete posts: "🦀 カニbokete" / blank / joke text.
   * Show the joke instead of the header (issue #9). */
  if (first === 'カニbokete' && lines.length >= 3) {
    var joke = stripEmoji(lines[2]);
    if (joke) return joke.slice(0, 40);
  }
  /* keep it short: 40 chars stays well under the watch-side buffer
   * even if every char is multi-byte UTF-8 */
  return first.slice(0, 40);
}

function koganiTitle(feedJson) {
  try {
    var feed = feedJson.feed || [];
    for (var i = 0; i < feed.length; i++) {
      var text = feed[i].post.record.text || '';
      if (stripEmoji(text.split('\n')[0]) === YOTA_HEADER) continue;
      var title = postTitle(text);
      if (title) return title;
    }
    return null; /* only yota in the window: keep the last bubble */
  } catch (e) {
    return null;
  }
}

function clampPct(v) {
  v = Number(v);
  if (isNaN(v) || v < 0) return null; /* -1 = feed not primed yet */
  return Math.min(100, Math.round(v));
}

function refresh() {
  getJSON(KOGANI_FEED_URL, function (err, json) {
    var msg = {};
    if (!err) {
      var title = koganiTitle(json);
      if (title) msg.BUBBLE_TEXT = title;
    } else {
      console.log('kogani fetch failed: ' + err);
    }
    getJSON(USAGE_URL, function (uerr, usage) {
      if (!uerr && usage) {
        var u5 = clampPct(usage['5h']);
        var uw = clampPct(usage.week);
        var uf = clampPct(usage.fable);
        if (u5 !== null) msg.U5H = u5;
        if (uw !== null) msg.UWEEK = uw;
        if (uf !== null) msg.UFABLE = uf;
      } else {
        console.log('usage fetch failed: ' + uerr);
      }
      if (Object.keys(msg).length > 0) {
        Pebble.sendAppMessage(msg, function () {
          console.log('sent: ' + JSON.stringify(msg));
        }, function (e) {
          console.log('send failed');
        });
      }
    });
  });
}

Pebble.addEventListener('ready', function () {
  console.log('pkjs ready');
  refresh();
  setInterval(refresh, REFRESH_MS);
});
