extension Pay {
    var breakdown: String {
        let kept = total > 0 ? Int((Double(takeHome) / Double(total) * 100).rounded()) : 0
        return "Of \(Format.dollars(total)): federal tax \(Format.dollars(federal)), state \(Format.dollars(state)), city \(Format.dollars(city)), "
            + "Social Security, Medicare and state insurance \(Format.dollars(payroll)), and your Roth 401(k) \(Format.dollars(own)). "
            + "That leaves \(Format.dollars(takeHome)) a year, or \(kept)%."
    }
}

extension Life {
    var ownShare: String {
        let limit = 2_450_000
        let room = limit - pay.own
        return "The most you can put in is \(Format.dollars(limit)) a year (2026, under age 50). The plan stops there, even if your percentage comes to more.\n\n"
            + "At \(LifeText.percent(value("own_401k") ?? 0)) of your total pay, you put in \(Format.dollars(pay.own)) a year. "
            + (room > 0 ? "You could add \(Format.dollars(room)) more." : "That's the limit.")
    }

    var companyShare: String {
        "What your company puts in on top. It doesn't count toward your own limit, and it isn't part of your take-home pay.\n\n"
            + "At \(LifeText.percent(value("match_401k") ?? 0)) of your total pay, that's \(Format.dollars(pay.match)) a year. Only your first $360,000 of pay can be matched."
    }
}
