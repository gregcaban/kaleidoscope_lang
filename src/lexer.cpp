#include "lexer.h"
#include <string>


static std::string IdentifierStr; // filled if current tok is tok_identifier
static double NumVal; //filled if current tok is tok_number 



int getnum(int &LastChar)
{
    std::string NumStr;
    bool SeenDecimalPoint = false;
    do
    {
        NumStr += LastChar;
        SeenDecimalPoint = LastChar == '.';
        LastChar = getchar();
    } while (isdigit(LastChar) || (LastChar == '.' && !SeenDecimalPoint)); // eat up all digits, including a signle decimal point  

    NumVal = strtod(NumStr.c_str(), 0);
    return tok_number;
}

int getidentifier(int &LastChar)
{
    IdentifierStr = LastChar;
    while (isalnum((LastChar = getchar()))) // we keep reading from stdin with getchar and assigning to LastChar until isalnum returns false (LastChar is not alphanumeric). Assignment returns the value which can be passed to isalnum
        IdentifierStr += LastChar;
    if (IdentifierStr == "def")
        return tok_def;
    if (IdentifierStr == "extern")
        return tok_extern;
    if (IdentifierStr == "if")
        return tok_if;
    if (IdentifierStr == "then")
        return tok_then;
    if (IdentifierStr == "else")
        return tok_else;
    if (IdentifierStr == "for")    
        return tok_for;
    if (IdentifierStr == "in")
        return tok_in;
    return tok_identifier;
}

static int gettok() {
    static int LastChar = ' ';
    while (isspace(LastChar))
        LastChar = getchar(); //eat all spaces

    if(isalpha(LastChar)) {
        return getidentifier(LastChar);
    }

    if(isdigit(LastChar) || LastChar == '.') { // Number: [0-9.]+
        return getnum(LastChar);
    }

    if (LastChar == '#') {
        // comment until end of line
        do 
            LastChar = getchar();
        while (LastChar != EOF && LastChar != '\n' && LastChar != '\r'); // eat up all chars until end of line
        
        if(LastChar != EOF) // if the file is not finished, read next token
            return gettok();
    }

    if (LastChar == EOF) 
        return tok_eof;

    // Otherwise, just return the character as its ascii value. This will be an operator character like ‘+’ 
    int ThisChar = LastChar;
    LastChar = getchar();
    return ThisChar;
    
}

std::string lexer_current_identifier() {
    return IdentifierStr;
}

double lexer_current_double() {
    return NumVal;
}

int lexer_next_token() {
    return gettok();
}