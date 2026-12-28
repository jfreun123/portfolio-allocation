import Foundation

struct HomeSums {
    let priceTag: Double
    let price: Double
    let upFront: Double
    let isPaidByFamily: Bool
    let monthly: Double
    let atEnd: Double

    init(_ decision: Decision, life: Life) {
        let rate = { (item: String, missing: Int) in Double(decision.value(item) ?? missing) / 10_000 }
        let today = Double(decision.value("asset_price") ?? 0)
        let inflation = 1 + Double(life.inflation) / 10_000
        let pace = (1 + rate("asset_growth", 0)) / inflation
        let wait = Double(life.start(decision) - life.firstAge)
        price = today * pow(pace, wait)
        priceTag = price * pow(inflation, wait)
        atEnd = today * pow(pace, Double(life.lastsTo - life.firstAge))
        let help = Double(max(decision.value("asset_help") ?? 0, 0))
        let due = price * rate("asset_down", 10_000)
        upFront = max(due - help, 0)
        isPaidByFamily = price > 0 && help >= price
        monthly = HomeSums.payment(max(price - due - max(help - due, 0), 0), yearlyRate: rate("asset_rate", 0))
    }

    static func payment(_ borrowed: Double, yearlyRate: Double) -> Double {
        let rate = yearlyRate / 12
        return rate == 0 ? borrowed / 360 : borrowed * rate / (1 - pow(1 + rate, -360))
    }
}
