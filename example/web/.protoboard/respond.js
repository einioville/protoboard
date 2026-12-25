// What the app's API sends, made of the plain fields a round gives.
protoboard.respond("car", car => ({
    vehicle: { display_name: car.name, updated_at: car.updated },
    battery: { percent: car.battery, range_km: car.range, state: car.charging ? "charging" : "idle" }
}))
