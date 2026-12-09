.pragma library

// Milliseconds as m:ss, or h:mm:ss from an hour.
function time(ms) {
    const total = Math.max(0, Math.floor(ms / 1000))
    const hours = Math.floor(total / 3600)
    const minutes = Math.floor(total / 60) % 60
    const seconds = String(total % 60).padStart(2, "0")
    return hours > 0 ? hours + ":" + String(minutes).padStart(2, "0") + ":" + seconds
                     : minutes + ":" + seconds
}

// "1 track", "12 tracks".
function count(n, one, many) {
    return n + " " + (n === 1 ? one : many)
}
