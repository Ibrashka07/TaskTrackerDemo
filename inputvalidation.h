#pragma once
#include <QLineEdit>
#include <QRegularExpressionValidator>
#include <QHostAddress>

namespace InputValidation {
inline void line(QLineEdit *edit, int limit) {
    edit->setMaxLength(limit);
    edit->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("[^\\\\p{Cc}]*")), edit));
}
inline bool required(const QLineEdit *edit) {
    return edit->hasAcceptableInput() && !edit->text().trimmed().isEmpty();
}
class Address final : public QValidator {
public:
    using QValidator::QValidator;
    State validate(QString &input, int &) const override {
        if (input.isEmpty()) return Intermediate;
        if (QHostAddress().setAddress(input)) return Acceptable;
        static const QRegularExpression partial(QStringLiteral("^[0-9A-Za-z:.%_-]+$"));
        return partial.match(input).hasMatch() ? Intermediate : Invalid;
    }
};
}
