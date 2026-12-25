import { fetchCar } from "./car.js"

// The app's card with the car's charge on it: <car-card></car-card>.
class CarCard extends HTMLElement {
    async connectedCallback() {
        this.className = "card"
        this.textContent = "Loading…"
        try {
            const { vehicle, battery } = await fetchCar()
            this.innerHTML = `<div class="dim"></div><div class="charge"></div><div class="dim range"></div>`
            this.children[0].textContent = vehicle.display_name
            this.children[1].textContent = battery.percent + " %"
            this.children[2].textContent = battery.range_km + " km" + (battery.state === "charging" ? " · charging" : "")
            this.children[1].style.cssText = "font-size: 48px; font-weight: 700; color: var(" + (battery.percent < 15 ? "--low" : "--text") + ")"
        } catch (error) {
            this.textContent = error.message
        }
    }
}
customElements.define("car-card", CarCard)
