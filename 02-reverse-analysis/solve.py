string_indexes = "6G1ECPKN>CN18G;ED8RQD:=7:@;7MTEDQAK2SGM5:IHNQ>AEM2"
string_operations = "22233301232120101011320313033011000313301133003212"
ideal_mas = "538d516572529818a465a76e61629d64373672140844736d375d642e310763341a1b181738"
string_ans = ""
target = bytes.fromhex(ideal_mas)
for p in range (0, 37):
    for candidate in range (32, 127):
        num = candidate
        for j in range (49, -1, -1):
            if ord(string_indexes[j]) - 48 == p:
                if string_operations[j] == "0":
                    num = (num - 1) % 256
                elif string_operations[j] == "1":
                    num = (num ^ 0x2F) % 256
                elif string_operations[j] == "2":
                    num = (num +51) % 256
                elif string_operations[j] == "3":
                    num = (num // 2) % 256
        if num == target[p]:
            string_ans += chr(candidate)
            break
print(string_ans, len(string_ans))


    