/*
 * Main for ui compiler for QSkinny.
 */
#include <iostream>
#include <filesystem>
#include <QtCore/QCoreApplication>
#include <QtCore/QCommandLineParser>
#include <QtCore/QFile>
#include <QtCore/QTextStream>
#include <QtCore/QString>
#include <QtCore/QStack>
#include <QtCore/QXmlStreamReader>
#include <qskinny/QskGlobal.h>

/*
 * If version number is not given from the compiler then default to "git",
 */
#ifndef PROGNAME
#define PROGNAME qskuic
#endif
#define PROGNAME_STR QT_STRINGIFY(PROGNAME)

/*
 * If version number is not given from the compiler then default to "git",
 */
#ifndef PROG_VERSION
#define PROG_VERSION git
#endif
#define VERSION_STR QT_STRINGIFY(VERSION)

/*
 * Types of value types. Each of these has it's own tag.
 */
enum ValueType {
	OBJECT,
	NUMBER,
	QSTRING,
	CSTRING,
	SSTRING,
	BOOL,
	ENUM,
	RECT,
};

// See below this is just forward dec.
struct ValueObjectType;
struct ValueString;
struct ValueRect;

/*
 * Types of structures parameter list may point to.
 */
union ParameterListTypes {
	void *shadow;
	ValueType *type;
	ValueString *str;
	ValueObjectType *obj;
	ValueRect *rect;

	ParameterListTypes(ValueString *str) {
		this->str = str;
	}

	ParameterListTypes(ValueObjectType *obj) {
		this->obj = obj;
	}

	ParameterListTypes(ValueRect *rect) {
		this->rect = rect;
	}
};

/*
 * Alias QList for the parametrers list.
 */
typedef QList<union ParameterListTypes> ParameterList;

/*
 * For simple value type structure stored is just QString since we just pasting it to the output.
 */
typedef struct ValueString {
	// Type of value this is.
	ValueType type;
	// Value for the type.
	QString value;

	ValueString(ValueType type, QString value) {
		this->type = type;
		this->value = value;
	}
} ValueString;

/*
 * Object valie type is special as the it has it's own ParameterList for the constructor.
 */
typedef struct ValueObjectType {
	// Type of the value. Must be `ValueType::OBJECT`.
	ValueType type;

	// Type of the object value a.k.a reference or pointer.
	enum ObjType {
		NORMAL,
		ALLOCATED,
	} objtype;

	// Name of the object.
	QString objname;

	// List of parameters to the constructor of the object.
	ParameterList parameters;

	/*
	 * Since there is only one type force it by constructor. Also for object name.
	 */
	ValueObjectType(QString objname, ObjType type) {
		this->type = ValueType::OBJECT;
		this->objname = objname;
		this->objtype = type;
		this->parameters = ParameterList();
	}

} ValueObjectType;

/*
 * Special type for the QRect. QRect is not used since QString is used in generation anyway.
 */
typedef struct ValueRect {
	// Type must be QRect.
	ValueType type;
	// Corresponce to QRect::x
	QString x;
	// Corresponce to QRect::y
	QString y;
	// Corresponce to QRect::width
	QString width;
	// Corresponce to QRect::height
	QString height;

} ValueObjectRect;

/*
 * Structure for the controls property.
 */
typedef struct ControlProperty {
	// Name of the property.
	QString property;
	// List of the parameters for the set method.
	ParameterList parameters;
} ControlProperty;

/*
 * Since multiple places need to free a parameter list have a function to free them.
 */
static void free_parameter_list(ParameterList &list) {
	for(auto param : list) {
		switch(*param.type) {
			case ValueType::OBJECT:
				free_parameter_list(param.obj->parameters);
				delete param.obj;
				break;
			case ValueType::RECT:
				delete param.rect;
				break;
			default:
				delete param.str;
				break;
		}
	}
}

// Forward decleration.
struct ControlNode;

/*
 * Structure stores a base control tree of ControlNodes. Base can have properties a variable name but mainly has pointers to
 * to ControlNode children.
 *
 * Note that ControlNode structure is made out of ControlTree structure.
 */
struct ControlTree {
	// Pointer to sibling of ControlNode or to the tree of ControlNodes.
	ControlNode *next;

	// Pointer to to last child control of this control.
	// USE ADDING NOT FOR PROCESSING!
	ControlNode *lastchild;

	// Name of the variable in the structure.
	QString variablename;

	// Properties to be set during the setup call.
	QList<ControlProperty *> properties;

	~ControlTree() {
		// We need to deallocate the properties.
		// We do not deallocate ConrolNode pointers to keep a processing not hit free after use.
		for(auto prop : this->properties) {
			free_parameter_list(prop->parameters);
			delete prop;
		}
	}
};

/*
 * Control node is the n-tree node representing a control. Tree is generated parent to child. Parent only connections
 * to one sibling which connections to other childer. This done because easy dynamic response and we most likelly
 * have to multiple passes of generation.
 */
typedef struct ControlNode : ControlTree {
	// Pointer to first child of this control which through you get the other childern.
	struct ControlNode *firstchild;

	// Pointer to the parent control.
	struct ControlNode *parent;

	// Name of the control.
	QString controlname;

	// Flag zone for the control to save memory on bools.
	struct {
		// Indicates was the control prefixed with "c:" or not when parsed.
		// TODO: Is there a way get rid of this....
		bool prefixed : 1;
	} flags;
} ControlNode;

/*
 * Sepcial variable to indicate empty string. Used as intialization for some QStrings.
 */
static const QString Empty = QStringLiteral("");

/*
 * List of tag name in constant strings to avoid writting errors when used multiple times.
 */
static const QString TagUi = QStringLiteral("ui");
static const QString TagExportMacro = QStringLiteral("exportmacro");
static const QString TagAuthor = QStringLiteral("author");
static const QString TagDescription = QStringLiteral("description");
static const QString TagInclude = QStringLiteral("include");
static const QString TagStruct = QStringLiteral("struct");
static const QString TagProperties = QStringLiteral("properties");
static const QString TagConnection = QStringLiteral("connection");
static const QString TagSender = QStringLiteral("sender");
static const QString TagSignal = QStringLiteral("signal");
static const QString TagReceiver = QStringLiteral("receiver");
static const QString TagSlot = QStringLiteral("slot");
static const QString TagObject = QStringLiteral("object");
static const QString TagNumber = QStringLiteral("number");
static const QString TagQString = QStringLiteral("qstring");
static const QString TagCString = QStringLiteral("cstring");
static const QString TagSString = QStringLiteral("sstring");
static const QString TagBool = QStringLiteral("bool");
static const QString TagEnum = QStringLiteral("enum");
static const QString TagRect = QStringLiteral("rect");

/*
 * List of attribute name for each tag in constant strings to avoid writting errors when used multiple times.
 */
static const QString TagObjectAttrName = QStringLiteral("name");
static const QString TagControlAttrName = TagObjectAttrName;
static const QString TagStructAttrName = TagObjectAttrName;
static const QString TagIncludeAttrLocation = "location";

/*
 * Just string for the "->" which is used in C/C++ reference member of pointer.
 */
static const QString RefPointer = QStringLiteral("->");

/*
 * Just a zero for returning a zero from special case parsing.
 */
static const QString Zero = QStringLiteral("0");

/*
 * Write standardized error message start to standard error.
 */
static inline void msg_error_start() {
	std::cerr << "ERROR:" PROGNAME_STR ": ";
}
/*
 * write startized error message end to standard error.
 */
static inline void msg_error_end() {
	// Use std::endl for the error messasge since flush is good do when error.
	std::cerr << std::endl;
}

/*
 * Macro make it easier to produce error message functions.
 */
#define STANDARD_ERROR(msg) \
	msg_error_start();        \
	std::cerr << msg;         \
	msg_error_end()

/*
 * Standardized error for the unknown tag under some other tag.
 */
static inline void msg_error_unknown_tag(const QString &tag, QStringView unknown) {
	STANDARD_ERROR("Unknown tag under \"" << tag.toStdString() << "\" tag. Tag found was \"" << unknown.toString().toStdString() << "\".");
}

/*
 * Standardized error for the unknown attribute under parent tag.
 */
static inline void msg_error_unknown_attribute(const QString &tag, QStringView attr) {
	STANDARD_ERROR("Unknown attribute in \"" << tag.toStdString() << "\" tag. Attribute found was \"" << attr.toString().toStdString() << "\".");
}

/*
 * Standardized error for the mandatory attribute not been given.
 */
static inline void msg_error_mandatory_attribute_missing(const QString &tag, const QString &attr) {
	STANDARD_ERROR("Did not find mandatory attribute \"" << attr.toStdString() << "\" for tag \"" << tag.toStdString() << "\".");
}

/*
 * Standardized error for attribute been out of specified values.
 */
static inline void msg_error_attribute_value_out_of_bound(const QString &tag, const QString &attr) {
	STANDARD_ERROR("Unknown value for attribute \"" << attr.toStdString() << "\" in \"" << TagInclude.toStdString() << "\" tag.");
}

/*
 * Standarsized error for the mandatory tag has not been given.
 */
static inline void msg_error_mandatory_tag_missing(const QString &tag, const QString &missingtag) {
	STANDARD_ERROR("Missing mandatory tag inside tag \"" << tag.toStdString() << "\". Tag missing is \"" << missingtag.toStdString() << "\"");
}

/*
 * Standarsized error when tag has no attributes but one has been give.
 */
static inline void msg_error_attribute_in_no_attribute_tag(const QString &tag) {
	STANDARD_ERROR("Tag \"" << tag.toStdString() << "\" should not have any attributes!");
}

/*
 * Standardized error for the ending of the tag not matching start tag.
 */
static inline void msg_error_tag_end_did_not_match(const QString &starttag, QStringView foundend) {
	STANDARD_ERROR("Tag \"" << starttag.toStdString() << "\" was not closed. Check tag endings. Ending found was \"" << foundend.toString().toStdString() << "\"");
}

/*
 * Standardized error indicating that inside tag is general text when tag should not have general text inside of it.
 */
static inline void msg_error_tag_does_not_support_general_text(const QString &tag) {
	STANDARD_ERROR("Tag \"" << tag.toStdString() << "\" does not support general text.");
}

/*
 * Standardized error indicating that inside tag should only be general text.
 */
static inline void msg_error_tag_should_have_only_general_text(const QString &tag) {
	STANDARD_ERROR("Inside tag " << tag.toStdString() << " has to be just text.");
}

/*
 * Standardized error to indicate general text was not valid value for boolean.
 */
static inline void msg_error_general_text_not_valid_boolean(const QString &tag) {
	STANDARD_ERROR("General text inside of \"" << tag.toStdString() << "\" is not valid boolean value.");
}

/*
 * Support function to free the control tree. Called on error.
 */
static void free_control(ControlNode *root) {
	ControlNode *head = root;
	ControlNode *freeme;
	// Move to child leaf before starting to delete.
	while(head->firstchild != nullptr) head = head->firstchild;

	// From the "first" leaf start moving leaf to leaf deleting control as we go.
	while(head != root) {
		freeme = head;
		if(head->next != nullptr) {
			do {
				// Free previous sibling
				head = head->next;
				delete freeme;

				// Sibling may go deeper then leaf we were at.
				while(head->firstchild != nullptr) head = head->firstchild;

				// We are going to free this control regardless.
				freeme = head;
			} while(head->next != nullptr);
		}
		// Free the last child.
		head = head->parent;
		delete freeme;
	}

	// We delete root manually.
	delete root;
}

/*
 * Support function to genericly free members or a QList. Leaves dangling pointers as it may not be nessacary to remove them.
 */
template <typename T> static inline void free_qlist_members(QList<T *> &list) {
	for(T *freeme : list) delete freeme;
}

/*
 * Parse a internals of pure text tag. Needs tag name for the error messages.
 */
static QString parse_text_tag(QXmlStreamReader *reader, const QString &nodename, bool &ok) {
	auto nodeid = reader->readNext();
	if(nodeid == QXmlStreamReader::TokenType::Characters) {

		// Before returning the check that end tag is reached for given node.
		// Return value is cached for time being. Note also that QStringView returned by reader
		// would change before is is used so we need to change it to solid memory.
		QString returner = reader->text().toString();

		reader->readNext();
		if(reader->isEndElement()) {
			if(reader->name() == nodename) {
				ok = true;
				return returner;
			}
			else {
				msg_error_tag_end_did_not_match(nodename, reader->name());
				ok = false;
				return Empty;
			}
		}
		else {
			msg_error_tag_should_have_only_general_text(nodename);
			ok = false;
			return Empty;
		}
	}
	else {
		msg_error_tag_should_have_only_general_text(nodename);
		ok = false;
		return Empty;
	}
}

/*
 * If tag only accepts an integer child this function can be used to parse the result.
 */
static QString parse_integer_tag(QXmlStreamReader *reader, QString nodename, bool &ok) {
	QString text = parse_text_tag(reader, nodename, ok);

	if(ok == false) {
		return Empty;
	}

	// If we get empty text we interpert it as zero.
	if(text.isEmpty()) {
		ok = true;
		return Zero;
	}

	// Check if the text is a valid integer representation
	int i = 0;

	// Check for optional sign
	if(text[0] == '+' || text[0] == '-') {
		i = 1;
		// If we only have sign we do not consider string valid number.
		if(text.length() == 1) {
			ok = false;
			return Empty;
		}
	}

	// Check remaining characters are digits
	for(; i < text.length(); i++) {
		if(!text[i].isDigit()) {
			ok = false;
			return Empty;
		}
	}

	ok = true;
	return text;
}

/*
 * Parse a floating point from the text string.
 */
static QString parse_float_tag(QXmlStreamReader *reader, QString nodename, bool &ok) {
	QString text = parse_text_tag(reader, nodename, ok);

	if(ok == false) {
		return Empty;
	}

	// Special handle case where string is empty. This is interperted as zero.
	if(text.isEmpty()) {
		ok = true;
		return Zero;
	}

	// Check if the text is a valid float representation
	int i = 0;

	// Check for optional sign
	if(text[0] == '+' || text[0] == '-') {
		i = 1;
		// If only sign is given we consider that invalid.
		if(text.length() == 1) {
			ok = false;
			return Empty;
		}
	}

	for(; i < text.length(); i++) {
		if(text[i] == '.') {
			// We have found a digit so now we can speed up dectection by
			// just checking everything is a digit.
			i++;
			for(; i < text.length(); i++) {
				if(!text[i].isDigit()) {
					ok = false;
					return Empty;
				}
			}

			break;
		}
		else if(!text[i].isDigit()) {
			ok = false;
			return Empty;
		}
	}

	ok = true;
	return text;
}

/*
 * Moves reader to next token and returns is document end reached or end element not reached.
 * Moves over any whitespace characters and comments.
 */
static inline bool move_to_next_token_in_element(QXmlStreamReader *reader, QXmlStreamReader::TokenType &token) {
	bool ok;
	do {
		token = reader->readNext();
	} while(((token == QXmlStreamReader::Characters && reader->isWhitespace()) || token == QXmlStreamReader::Comment) && !reader->atEnd());
	return !reader->atEnd() && token != QXmlStreamReader::TokenType::EndElement;
}

/*
 * Parses the property tag that was hit during processing. Property name, tag of that property can be different.
 * For example: Tag "p.Text" will have propname is "Text" but tagname is still "p.Text".
 */
static ControlProperty *parse_property_tag(QXmlStreamReader *reader, QString tagname, QString propname) {
// Support macro for the repeative task of freeing allocated memory in-case of
// parsing error.
#define RETURN_ERROR                  \
	{                                   \
		delete prop;                      \
		return nullptr;                   \
	}

// Support macro to check in this function that tag which does not have attributes does not have attributes.
#define CHECK_NO_ATTRIBTUES(tag)                  \
	if(reader->attributes().count() > 0) {          \
		msg_error_attribute_in_no_attribute_tag(tag); \
		RETURN_ERROR;                                 \
	}

	// Allocate the new property first so it is clear where parameters are stored and at error we have to free
	// what we allocated.
	auto prop = new ControlProperty;
	prop->property = propname;
	prop->parameters = ParameterList();

	// Since object tag takes in same tags as properties use stack to push what list is been updated.
	typedef QPair<ParameterList &, QString &> StackSlot;
	QStack<StackSlot> stack;
	stack.push(StackSlot(prop->parameters, tagname));

	QXmlStreamReader::TokenType token;
	do {
		while(move_to_next_token_in_element(reader, token)) {

			switch(token) {
				case QXmlStreamReader::TokenType::StartElement:
				{
					QStringView name = reader->name();
					if(name == TagObject) {

						// Default values for the Object type.
						QString nameobj = Empty;
						ValueObjectType::ObjType type = ValueObjectType::ObjType::ALLOCATED;

						for(auto attr : reader->attributes()) {
							QStringView attrname = attr.name();
							if(attrname == TagObjectAttrName) {
								nameobj = attr.value().toString();
							}
							else if(attrname == "type") {
								QStringView val = attr.value();
								if(val == "normal") {
									type = ValueObjectType::ObjType::NORMAL;
								}
								else if(val == "allocated") {
									type = ValueObjectType::ObjType::ALLOCATED;
								}
								else {
									msg_error_unknown_attribute(TagObject, attrname);
									RETURN_ERROR;
								}
							}
						}

						// Name is mandatory so check it is there.
						if(nameobj == Empty) {
							msg_error_mandatory_attribute_missing(TagObject, TagObjectAttrName);
							RETURN_ERROR;
						}

						// Allocate an object and place push to a stack next new parameter list.
						auto object = new ValueObjectType(nameobj, type);

						ParameterList &list = stack.top().first;
						list.append(object);

						stack.push(StackSlot(object->parameters, (QString &)TagObject));
					}
					else if(name == TagNumber) {
						CHECK_NO_ATTRIBTUES(TagNumber);

						bool ok;
						QString number = parse_float_tag(reader, TagNumber, ok);
						if(!ok) RETURN_ERROR;
						stack.top().first.append(new ValueString(ValueType::NUMBER, number));
					}
					else if(name == TagQString) {
						CHECK_NO_ATTRIBTUES(TagQString);
						bool ok;
						QString value = parse_text_tag(reader, TagQString, ok);
						if(ok == false) RETURN_ERROR;
						stack.top().first.append(new ValueString(ValueType::QSTRING, value));
					}
					else if(name == TagCString) {
						CHECK_NO_ATTRIBTUES(TagCString);
						bool ok;
						QString value = parse_text_tag(reader, TagCString, ok);
						if(ok == false) RETURN_ERROR;
						stack.top().first.append(new ValueString(ValueType::CSTRING, value));
					}
					else if(name == TagSString) {
						CHECK_NO_ATTRIBTUES(TagSString);
						bool ok;
						QString value = parse_text_tag(reader, TagSString, ok);
						if(ok == false) RETURN_ERROR
						stack.top().first.append(new ValueString(ValueType::SSTRING, value));
					}
					else if(name == TagBool) {
						CHECK_NO_ATTRIBTUES(TagBool);

						bool ok;
						QString boolean = parse_text_tag(reader, TagBool, ok);
						if(ok == false) RETURN_ERROR;

						// Check that we have ether true or false or any upper case variant.
						//
						// NOTE: Qt's `QString::toLower()` makes a copy so we are avoiding that here.
						int len = boolean.length();
						if(len == 4) {
							// Is it true?
							for(int i = 0; i < 4; i++) {
								boolean[i] = boolean[i].toLower();
							}
							if(boolean != "true") {
								msg_error_general_text_not_valid_boolean(TagBool);
								RETURN_ERROR
							}
						}
						else if(len == 5) {
							// Is is false
							for(int i = 0; i < 5; i++) {
								boolean[i] = boolean[i].toLower();
							}
							if(boolean != "false") {
								msg_error_general_text_not_valid_boolean(TagBool);
								RETURN_ERROR
							}
						}
						else msg_error_general_text_not_valid_boolean(TagBool);

						stack.top().first.append(new ValueString(ValueType::BOOL, boolean));
					}
					else if(name == TagEnum) {
						CHECK_NO_ATTRIBTUES(TagEnum);
						bool ok;
						QString enumValue = parse_text_tag(reader, TagEnum, ok);
						if(ok == false) RETURN_ERROR;
						stack.top().first.append(new ValueString(ValueType::ENUM, enumValue));
					}
					else if(name == TagRect) {

						CHECK_NO_ATTRIBTUES(TagRect);

						// Allocate the rectangle and then use try fill it in.
						auto rect = new ValueRect();
						rect->type = ValueType::RECT;

						while((token = reader->readNext()) && token != QXmlStreamReader::TokenType::EndElement && !reader->atEnd()) {

							name = reader->name();
							QString namesolid = name.toString();
							CHECK_NO_ATTRIBTUES(namesolid);

							switch(token) {
								case QXmlStreamReader::TokenType::StartElement:
								{
									bool ok;
									name = reader->name();

									QString value = parse_integer_tag(reader, namesolid, ok);
									if(name == "x") rect->x = value;
									else if(name == "y") rect->y = value;
									else if(name == "width") rect->width = value;
									else if(name == "height") rect->height = value;
									else {
										msg_error_unknown_tag(tagname, name);
										RETURN_ERROR
									}
									stack.top().first.append(rect);
								} break;
							}
						}
						stack.top().first.append(rect);
					}
					else {
						msg_error_unknown_tag(tagname, name);
						RETURN_ERROR
					}
					break;
				}
				case QXmlStreamReader::TokenType::Characters:
					if(reader->isWhitespace()) {
						continue;
					}
					msg_error_tag_does_not_support_general_text(tagname);
					RETURN_ERROR
			}
		}

		// Checking that property tag was ended.
		if(reader->name() != stack.top().second) {
			msg_error_tag_end_did_not_match(stack.top().second, reader->name());
			RETURN_ERROR
		}
		stack.pop();
	} while(!stack.isEmpty());

	return prop;

// Undefine support macros for reuse in other places.
#undef RETURN_ERROR
#undef CHECK_NO_ATTRIBTUES
}

/*
 * Handles p.<property> tag when caller knows that is the tag. Done mostly to get same error message to multiple place in code.
 */
static ControlProperty *parse_pdotproperty_tag(QXmlStreamReader *reader, QString tagname) {
	if(tagname.length() <= 2) {
		STANDARD_ERROR("Syntax error. No property name was given after \"p.\" in property tag.\n");
		exit(1);
	}
	QString propname = tagname.sliced(2);
	return parse_property_tag(reader, tagname, propname);
}

/*
 * Allocate new control node with default initialization on some members and others given as parameters.
 */
static ControlNode *allocate_control_node(QString cntrlname, QString varname, ControlNode *parent, bool prefixed) {
	ControlNode *newnode = new ControlNode;
	newnode->next = nullptr;
	newnode->firstchild = nullptr;
	// NOTE: Pointer trick to avoid checking does firstchild exist or not.
	//       Works only if sibling is the first pointer the list.
	newnode->lastchild = (ControlNode *)&newnode->firstchild;
	newnode->parent = parent;
	newnode->controlname = cntrlname;
	newnode->variablename = varname;
	newnode->flags.prefixed = prefixed;
	return newnode;
}

/*
 * Add given string to the stream by adding quotes around it. Also sanity checks the string for quote marks and other specials.
 */
static void generate_controls_setup_string_helper(QTextStream &stream, QString &value) {
	// Add the starting quotation marks.
	stream << '\"';

	// There are some character that should be specially handled so that they come out right
	// and do not cause odd cutts in the strings.
	for(QChar c : value) {
		if(c == '\"') {
			stream << "\\\"";
		}
		else if(c == '\\') {
			stream << "\\\\";
		}
		else if(c == '\n') {
			stream << "\\n";
		}
		else if(c == '\e') {
			stream << "\\e";
		}
		else if(c == '\r') {
			stream << "\\r";
		}
		else {
			// Add the character to the stream since it is supose to be safe after checks.
			stream << c;
		}
	}

	// Add the ending quotation mark.
	stream << '\"';
}

/*
 * Generate the properties from give list of properties.
 */
static void generate_properties(QTextStream &stream, QList<ControlProperty *> properties, const QString &varname) {
	// Generate property setters.
	for(auto &property : properties) {
		QString propname = property->property;

		stream << "\t\t" << varname << RefPointer << "set" << propname << "(";

		// How paramter is given out depends upon it's type.
		//
		// We need special handling for object value type since it may have multiple parameters and set method call it self may have
		// multiple parameters. Hence, we have a stack which we push parameter list and index to point where in the list we are.
		//
		// First we push properties parameter list to the stack. Then if object value is encoundered we push that to the stack.
		// Top of the stack get's popped when list is handled fully. We loop untill stack is emptied. Each cycle we handle next
		// parameter of the top most list in the stack.
		//
		// This way when object value type is hit we handle it's paramters before moving back to handle previous list's next parameter list.
		QStack<QPair<ParameterList &, int>> stack;
		stack.append(std::pair<ParameterList &, int>(property->parameters, 0));
		do {
			auto &list = stack.top();
			if(list.second < list.first.count()) {

				// Quary next paramter from the list and move the index right after.
				ParameterListTypes types = list.first.at(list.second);

				// Check are we not procesing zeroth parameter which mean seperator comma should be added.
				if(list.second > 0) stream << ", ";

				// Could be placed lower in the code but it is nicer to read if this is here.
				list.second++;

				switch(*types.type) {
					case ValueType::OBJECT:
						if(types.obj->objtype == ValueObjectType::ObjType::ALLOCATED) stream << "new ";
						stream << types.obj->objname << "(";
						stack.append(std::pair<ParameterList &, int>(types.obj->parameters, 0));
						break;
					case ValueType::RECT:
						stream << "QRect(" << types.rect->x << ", " << types.rect->y << ", " << types.rect->width << ", " << types.rect->height << ")";
						break;
					case ValueType::NUMBER:
					case ValueType::BOOL:
					case ValueType::ENUM:
						// We have previously already handled the number and bool to be
						// correct format so we can just push them to the stream.
						stream << types.str->value;
						break;
					case ValueType::CSTRING:
						// Regular char string we just have to add quotes around value.
						generate_controls_setup_string_helper(stream, types.str->value);
						break;
					case ValueType::QSTRING:
						stream << "QString(";
						generate_controls_setup_string_helper(stream, types.str->value);
						stream << ")";
						break;
					case ValueType::SSTRING:
						stream << "std::String(";
						generate_controls_setup_string_helper(stream, types.str->value);
						stream << ")";
						break;
				}
			}
			else {
				// We have hit end of a paramter list. We must place closing bracket.
				// We than pop the stack.
				stream << ")";
				stack.pop();

				if(stack.isEmpty()) break;
			}
		} while(true);
		stream << ";\n";
	}
}

/*
 * Generate the setup commands for given control.
 */
static void generate_controls_setup(QTextStream &stream, ControlNode *node) {
	// Generate the allocation command.
	// NOTE: We do not need to deacllocate long as QQuick scene had pointer to this.
	stream << "\t\t" << node->variablename << " = new " << node->controlname << "(" << node->parent->variablename << ");\n";

	// Set the variable name as the object name for easier to find the control.
	stream << "\t\t" << node->variablename << RefPointer << "setObjectName(QString(\"" << node->variablename << "\"));\n";

	generate_properties(stream, node->properties, node->variablename);

	// Have some space at the end for confurtable human review.
	stream << "\n";
}

/*
 * Start of the program. Drives the compilation.
 */
int main(int argn, char **argv) {

	QCoreApplication app(argn, argv);
	QCoreApplication::setApplicationName(PROGNAME_STR);
	QCoreApplication::setApplicationVersion(VERSION_STR);

	QCommandLineParser parser;

	parser.setApplicationDescription("User interface compiler for QSkinny version " QSK_VERSION_STR);
	QCommandLineOption outputoption = {QStringList({QStringLiteral("o"), QStringLiteral("output")}), "Write generated file to location in <file>.", "file"};
	parser.addOption(outputoption);
	parser.addPositionalArgument("qskuicfile", "Source UIC file.", "<qskuic file>");
	parser.addHelpOption();
	parser.addVersionOption();

	parser.process(app);

	const QStringList srcfiles = parser.positionalArguments();
	if(srcfiles.count() == 0) {
		std::cerr << "No source files to compile. Exiting..." << std::endl;
		return 0;
	}

	// Allow multiple files to specified but do not advertise.
	// Feature maybe removed.
	const QString srcfile = srcfiles.at(0);
	QFile file(srcfile);
	if(!file.open(QIODevice::ReadOnly)) {
		STANDARD_ERROR("Source file not found!");
		return 1;
	}

	QXmlStreamReader xmlreader;
	xmlreader.setDevice(&file);

	// NOTE: Constructing `QTextStream` allocates memory it is constructed.
	//       Constructor is run for decelration alone :<
	QTextStream outputfile = QTextStream();

	if(parser.isSet(outputoption)) {
		// Create the output file and path.
		std::filesystem::path outputfilepath = parser.value(outputoption).toStdString();
		if(std::filesystem::exists(outputfilepath)) {
			// Create the directories up to the file.
			std::filesystem::create_directories(outputfilepath.parent_path());
		}

		// Open the file and then aias to QDataStream for writting.
		auto file = new QFile(outputfilepath);
		if(file->open(QIODeviceBase::OpenMode::enum_type::Truncate | QIODeviceBase::OpenMode::enum_type::WriteOnly) == false) {
			STANDARD_ERROR("Could not open the output file!");
			return 1;
		}

		outputfile.setDevice(file);
	}
	else {
		// Default to standard output.
		auto stdoutqfile = new QFile();
		if(stdoutqfile->open(stdout, QIODeviceBase::OpenMode::enum_type::WriteOnly) == false) {
			STANDARD_ERROR("Could not open the stdout for a file?");
			return 1;
		}
		outputfile.setDevice(stdoutqfile);
	}

	// Variable to store is there parsing error.
	// Parsing error is non-zero value.
	int parseerror = 0;
#define ERROR_CLOSE       \
	{                       \
		parseerror = 1;       \
		goto jmp_ERROR_CLOSE; \
	}

	{

		// String to store information used in overviwer comment.
		QString description = Empty;
		QString author = Empty;

		// Macro added class to control export in some languages.
		QString exportmacro = Empty;

		// List to store includes.
		QList<QString> systemincludes;
		QList<QString> localincludes;

		// There is start document node which we do not need so take it out.
		xmlreader.readNext();

		QXmlStreamReader::TokenType token;
		while((token = xmlreader.readNext()) != QXmlStreamReader::EndDocument && !xmlreader.hasError()) {

			if(token == QXmlStreamReader::StartElement) {
				QStringView name = xmlreader.name();
				if(name == TagUi) {
					// Parse the root "ui" element and its children
					QXmlStreamAttributes attributes = xmlreader.attributes();
					QString version = attributes.value("version").toString();
					if(version.isEmpty()) {
						version = "0.0";
					}

					// Read all children of the "ui" element.
					// If we hit EndElement it must be end of "ui" tag.
					while(move_to_next_token_in_element(&xmlreader, token)) {

						name = xmlreader.name();
						if(name == TagExportMacro) {
							// Do not allow anything else then character node.
							bool ok;
							exportmacro = parse_text_tag(&xmlreader, TagExportMacro, ok);
							if(ok == false) ERROR_CLOSE;
						}
						else if(name == TagAuthor) {
							// Do not allow anything else then character node.
							bool ok;
							author = parse_text_tag(&xmlreader, TagAuthor, ok);
							if(ok == false) ERROR_CLOSE;
						}
						else if(name == TagDescription) {
							// Do not allow anything else then character node.
							bool ok;
							description = parse_text_tag(&xmlreader, TagDescription, ok);
							if(ok == false) ERROR_CLOSE;
						}
						else if(name == TagInclude) {
							// Check the 'location' attribute
							QXmlStreamAttributes attrs = xmlreader.attributes();

							// Assume system include by default.
							enum { LOCAL, SYSTEM } localorsystem = SYSTEM;
							for(int i = 0; i < attrs.size(); i++) {
								QStringView attrname = attrs.at(i).name();
								if(attrname == TagIncludeAttrLocation) {
									QString value = attrs.at(i).value().toString();
									if(value == "local") {
										localorsystem = LOCAL;
									}
									else if(value != "system") {
										msg_error_attribute_value_out_of_bound(TagInclude, TagIncludeAttrLocation);
										ERROR_CLOSE;
									}
								}
								else {
									msg_error_unknown_attribute(TagInclude, attrname);
									ERROR_CLOSE;
								}
							}

							// Read the include value
							bool ok;
							QString include = parse_text_tag(&xmlreader, TagInclude, ok);
							if(ok == false) ERROR_CLOSE;

							if(localorsystem == SYSTEM) localincludes.append(include);
							else systemincludes.append(include);
						}
						else if(name == TagStruct) {

							// Generate the output comment
							outputfile << QByteArray("/*\nThis file was generated by " PROGNAME_STR ".\n");
							if(description != Empty) outputfile << description.toUtf8() << QByteArray("\n");
							if(author != Empty) outputfile << QByteArray("Author: ") + author.toUtf8() + QByteArray("\n");
							outputfile << QByteArray("*/\n");

							// Output includes
							for(auto include : systemincludes) {
								outputfile << QByteArray("#include <") << include.toUtf8() << ">\n";
							}
							for(auto include : localincludes) {
								outputfile << QByteArray("#include \"") << include.toUtf8() << "\"\n";
							}

							// Extract classname and optional attributes
							QXmlStreamAttributes attrs = xmlreader.attributes();
							QStringView classname;
							QStringView classparenttype = QStringLiteral("QskItem");
							for(int i = 0; i < attrs.size(); i++) {
								QStringView attrname = attrs.at(i).name();
								if(attrname == "name") {
									classname = attrs.at(i).value();
								}
								else if(attrname == "parent"){
									classparenttype = attrs.at(i).value();
								}
								else {
									msg_error_unknown_attribute(TagStruct, attrname);
									ERROR_CLOSE;
								}
							}

							if(classname == Empty) {
								msg_error_mandatory_attribute_missing(TagStruct, TagStructAttrName);
								ERROR_CLOSE;
							}

							// Start generating the struct
							outputfile << QByteArray("\nstruct ") << classname << " {\n\n";

// Support macro to have less typing per error.
#define ERROR_CLOSE_CONTROL        \
	free_qlist_members(connections); \
	free_control(tree.next);         \
	ERROR_CLOSE;

							// Pointer to the first children of the root control.
							// NOTE: Root does not exist as ControlNode.
							ControlTree tree;
							tree.lastchild = (ControlNode *)&tree.next;
							tree.variablename = QStringLiteral("parent");

							// If signals and slot are connected we need to store them for later. Since we do not know which order
							// memory is allocated we first allocate memory for each control and then print out connections.
							struct Connection {
								QString sender;
								QString receiver;
								QString signal;
								QString slot;
								struct {
									bool slotissignal : 1;
								} flags;
							};
							QList<Connection *> connections = {};

							// Processing head for the treeroot.
							// Initialized to the address of treeroot so that first child can be allocated like there is `ControlNode`.
							ControlNode *processinghead = (ControlNode *)&tree;

							while(move_to_next_token_in_element(&xmlreader, token) || xmlreader.name() != TagStruct) {
								switch(token) {
									case QXmlStreamReader::TokenType::Invalid:
										STANDARD_ERROR("Invalid token encountered.");
										ERROR_CLOSE_CONTROL;
									case QXmlStreamReader::TokenType::StartElement:
									{
										QStringView name = xmlreader.name();
										if(name == TagProperties) {

											// Check that Properties tag does not have attributes.
											if(xmlreader.attributes().count() > 0) {
												msg_error_attribute_in_no_attribute_tag(TagProperties);
												ERROR_CLOSE_CONTROL;
											}

											// We expect only properties of the current control here on out. Parse untill end of the tag is reached.
											while(move_to_next_token_in_element(&xmlreader, token)) {
												if(token == QXmlStreamReader::StartElement) {
													QString tagname = QString(xmlreader.name());
													ControlProperty *prop;
													// Here we expect ether p.<property> or <property> tag.
													if(tagname.startsWith(QString("p."))) {
														prop = parse_pdotproperty_tag(&xmlreader, tagname);
													}
													else {
														prop = parse_property_tag(&xmlreader, tagname, tagname);
													}
													if(prop == nullptr) {
														ERROR_CLOSE_CONTROL;
													}

													processinghead->properties.append(prop);
												}
												else {
													STANDARD_ERROR("Expected start token for the property tag inside \"properties\", got token: " << token);
													ERROR_CLOSE_CONTROL;
												}
											}
										}
										else if(name == TagConnection) {

// Since in multiple places we need to check tag has no attributes we have a macro to this check.
// Subfunction value we would need to check anyway.
#define CHECK_NO_ATTRIBUTE_CONNECTION(tag)          \
	{                                                 \
		if(xmlreader.attributes().length() > 0) {       \
			msg_error_attribute_in_no_attribute_tag(tag); \
			delete newconnection;                         \
			ERROR_CLOSE_CONTROL;                          \
		}                                               \
	}

											// Create new connection. One needs to speficy some child tags for some information.
											// This information is plug straight to `Connection` structure.
											Connection *newconnection = new Connection();
											newconnection->sender = Empty;
											newconnection->signal = Empty;
											newconnection->receiver = Empty;
											newconnection->slot = Empty;

											while(move_to_next_token_in_element(&xmlreader, token)) {
												name = xmlreader.name();
												if(name == TagSender) {
													CHECK_NO_ATTRIBUTE_CONNECTION(TagSender);

													bool ok;
													newconnection->sender = parse_text_tag(&xmlreader, TagSender, ok);
													if(ok == false) {
														ERROR_CLOSE_CONTROL;
													}
												}
												else if(name == TagSignal) {
													CHECK_NO_ATTRIBUTE_CONNECTION(TagSignal);

													bool ok;
													newconnection->signal = parse_text_tag(&xmlreader, TagSignal, ok);
													if(ok == false) {
														ERROR_CLOSE_CONTROL;
													}
												}
												else if(name == TagReceiver) {
													CHECK_NO_ATTRIBUTE_CONNECTION(TagReceiver);

													bool ok;
													newconnection->receiver = parse_text_tag(&xmlreader, TagReceiver, ok);
													if(ok == false) {
														ERROR_CLOSE_CONTROL;
													}
												}
												else if(name == TagSlot) {
													// Check optional attributes about the signal.
													newconnection->flags.slotissignal = false;
													for(auto attr : xmlreader.attributes()) {
														QStringView name = attr.name();
														if(name == "issignal") {
															QStringView value = attr.value();
															if(value == "true") {
																newconnection->flags.slotissignal = true;
															}
															else if(value == "false")
																; // Value is already false...
															else {
																msg_error_unknown_attribute(TagSlot, name);
																delete newconnection;
																ERROR_CLOSE_CONTROL;
															}
														}
														else {
															msg_error_unknown_attribute(TagSlot, name);
															delete newconnection;
															ERROR_CLOSE_CONTROL;
														}
													}

													bool ok;
													newconnection->slot = parse_text_tag(&xmlreader, TagSlot, ok);
													if(ok == false) {
														ERROR_CLOSE_CONTROL;
													}
												}
												else {
													msg_error_unknown_tag(TagConnection, name);
													delete newconnection;
													ERROR_CLOSE_CONTROL;
												}
											}

											// Validate mandatory fields
											if(newconnection->sender.isEmpty()) {
												msg_error_mandatory_attribute_missing(TagConnection, TagSender);
												delete newconnection;
												ERROR_CLOSE_CONTROL;
											}

											if(newconnection->signal.isEmpty()) {
												msg_error_mandatory_attribute_missing(TagConnection, TagSignal);
												delete newconnection;
												ERROR_CLOSE_CONTROL;
											}

											if(newconnection->receiver.isEmpty()) {
												msg_error_mandatory_attribute_missing(TagConnection, TagReceiver);
												delete newconnection;
												ERROR_CLOSE_CONTROL;
											}

											if(newconnection->slot.isEmpty()) {
												msg_error_mandatory_attribute_missing(TagConnection, TagSlot);
												delete newconnection;
												ERROR_CLOSE_CONTROL;
											}

											// Add new connection to the the processing list.
											connections.append(newconnection);

#undef CHECK_NO_ATTRIBUTE_CONNECTION
										}
										else if(name.startsWith(QString("p."))) {
											// We have property directly under control without properties tag.

											auto prop = parse_pdotproperty_tag(&xmlreader, QString(name));
											if(prop == nullptr) {
												ERROR_CLOSE_CONTROL;
											}
											processinghead->properties.append(prop);
										}
										else {
											// We assume by default anything under struct or control tag is a other control tag.
											bool prefixed = false;
											if(name.startsWith(QString("c."))) {
												if(name.length() == 2) {
													STANDARD_ERROR("Syntax error. No control class was given after \"c.\".");
													ERROR_CLOSE_CONTROL;
												}
												name = name.sliced(2);
												prefixed = true;
											}

											QStringView varname = QStringView();
											for(auto attribute : xmlreader.attributes()) {
												QStringView attrname = attribute.name();
												if(attrname == "name") {
													varname = attribute.value();
												}
												else {
													msg_error_unknown_attribute(name.toString(), attrname);
													ERROR_CLOSE_CONTROL;
												}
											}

											if(varname.isNull()) {
												msg_error_mandatory_attribute_missing(name.toString(), TagControlAttrName);
												ERROR_CLOSE_CONTROL;
											}

											// Create controller node for the tree.
											ControlNode *newnode = allocate_control_node(QString(name), QString(varname), processinghead, prefixed);

											// Move processing head to the new child after we have updated current controls children status.
											processinghead->lastchild->next = newnode;
											processinghead->lastchild = newnode;
											processinghead = newnode;

											// Add control to the data structure.
											outputfile << '\t' << name << " *" << varname << ";" << "\n";
										}
									} break;
									case QXmlStreamReader::TokenType::EndElement:
									{
										// We need to check that tag ending is the correct one.
										QStringView name = xmlreader.name();
										if(!(processinghead->controlname == name || (processinghead->flags.prefixed && processinghead->controlname == name.sliced(2)))) {
											msg_error_tag_end_did_not_match(processinghead->controlname, name);
											ERROR_CLOSE_CONTROL;
										}

										// Move to parent as all of the siblings have been processed.
										processinghead = processinghead->parent;

									} break;
								}
							}

							// Adding `setup` method.
							// NOTE: We start with newline so that there is padding whatever is above the setup.
							outputfile << "\n\tvoid setup(" << classparenttype << " *" << tree.variablename << ") {\n";

							// Handle root item's property list.
							generate_properties(outputfile, tree.properties, tree.variablename);
							outputfile << "\n";

							// Second pass to the node tree.
							// We first go to deep and then start processing siblings, if sibling has children process them and go up the tree.
							//
							// Free the memory as you go so that we do not need to have third pass for the memory freeing good points.
							ControlNode *head = tree.next;

							while(head->firstchild != nullptr) {
								// Again we should generate what we are pointing at right now before moving to parent.
								generate_controls_setup(outputfile, head);
								head = head->firstchild;
							}
							ControlNode *temp;
							while(head != (ControlNode *)&tree.next) {

								temp = head;
								if(head->next != nullptr) {
									do {

										// Before moving to next sibling we should generate what we are pointing at right now.
										generate_controls_setup(outputfile, head);

										head = head->next;
										delete temp;

										while(head->firstchild != nullptr) {
											// Before moving to next sibling we should generate what we are pointing at right now.
											generate_controls_setup(outputfile, head);
											head = head->firstchild;
										}

										temp = head;
									} while(head->next != nullptr);

									// We need to generate before leaving since current thing head is pointing is not generated.
									generate_controls_setup(outputfile, head);
								}

								head = head->parent;
								delete temp;
							}

							// We need to add the connections to here.
							// NOTE: We assume sender and receiver as pointers type variables and that callbacks have parameters and class names.
							for(const auto connection : connections) {
								outputfile << "\t\tQObject::connect(" << connection->sender << ", SIGNAL(" << connection->signal << "), " << connection->receiver << ", SLOT(" << connection->slot << "));\n";
								delete connection;
							}

// Outside of this bracket errors need not to free the memory.
#undef ERROR_CLOSE_CONTROL

							// We need to close the `setup method`.
							outputfile << "\t}\n};\n";
						}
						else {
							msg_error_unknown_tag(TagUi, name);
							ERROR_CLOSE;
						}
					}

					// Check that end tag we hit was "ui".
					if(xmlreader.name() != TagUi) {
						msg_error_tag_end_did_not_match(TagUi, xmlreader.name());
						ERROR_CLOSE;
					}
				}
				else {
					STANDARD_ERROR("Unknown root tag found. Tag hit:" << name.toUtf8().toStdString());
					ERROR_CLOSE;
				}
			}
		}

		if(xmlreader.hasError()) {
			STANDARD_ERROR("Error parsing XML: " << xmlreader.errorString().toStdString());
			ERROR_CLOSE;
		}
	}

	jmp_ERROR_CLOSE:
	outputfile.flush();

	// Free the QFile for the output before exiting if it was allocated.
	delete outputfile.device();

	return parseerror;
}
