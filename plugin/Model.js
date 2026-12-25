// What the app says, checked before the bar shows it. Titles are file names, so
// they can hold anything.

const closed = { running: false, playing: false, shown: false, listening: false, script: "", file: "", secondsLeft: 0 }

function object(text) {
  if (typeof text !== "string" || text.length > 1000000) return null
  try {
    const value = JSON.parse(text)
    return value && typeof value === "object" && !Array.isArray(value) ? value : null
  } catch (error) {
    return null
  }
}

function line(value) {
  return typeof value === "string" ? value.replace(/[\u0000-\u001f\u007f]/g, " ").slice(0, 200) : ""
}

// The status file. It isn't there while the app is closed.
function status(text) {
  const value = object(text)
  if (!value || value.running !== true) return closed
  return {
    running: true,
    // Counting down is on its way to playing, and a click stops it too.
    playing: value.playing === true || value.countdown > 0,
    shown: value.shown === true,
    listening: value.listening === true,
    script: line(value.script),
    file: typeof value.file === "string" ? value.file : "",
    secondsLeft: value.secondsLeft > 0 && value.secondsLeft < 360000 ? value.secondsLeft : 0
  }
}

// The answer to "omaprompter list".
function scripts(text) {
  const value = object(text)
  if (!value || !Array.isArray(value.scripts)) return []
  return value.scripts.slice(0, 200)
    .filter(script => script && typeof script.file === "string" && script.file !== "")
    .map(script => ({ file: script.file, title: line(script.title) }))
}

function clock(seconds) {
  const whole = Math.round(seconds)
  return Math.floor(whole / 60) + ":" + String(whole % 60).padStart(2, "0")
}
