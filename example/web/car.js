// The app's access to its backend.
export async function fetchCar() {
    const answer = await fetch("/api/car")
    if (!answer.ok)
        throw new Error("The car did not answer (" + answer.status + ")")
    return answer.json()
}
export async function fetchTrips() {
    const answer = await fetch("/api/trips")
    return answer.ok ? answer.json() : []
}
