"""Run from the project root without compiling or launching an inferior:

lldb --no-lldbinit --batch -o 'target create /bin/echo' \
    -o 'command script import Application/src/commons/debug/illegal_array_lldb.py' \
    -o 'command script import Application/src/commons/debug/test_char_array_lldb.py' \
    -o 'script test_char_array_lldb.run(lldb.debugger)'
"""

import lldb


def run(debugger):
    target = debugger.GetSelectedTarget()
    text = target.GetModuleAtIndex(0).FindSection("__TEXT")
    assert target.SetSectionLoadAddress(text, text.GetFileAddress()).Success()
    strings = text.FindSubSection("__cstring")
    error = lldb.SBError()
    data = strings.GetSectionData()
    contents = data.ReadRawData(error, 0, min(data.GetByteSize(), 256))
    assert error.Success() and b"\0" in contents
    size = contents.index(b"\0") + 1
    address = strings.GetLoadAddress(target)
    reference_data = lldb.SBData.CreateDataFromUInt64Array(
        target.GetByteOrder(), target.GetAddressByteSize(), [address]
    )

    for qualifier in ("", "const "):
        array_type = target.EvaluateExpression(
            f"({qualifier}char (*)[{size}])0"
        ).GetType().GetPointeeType()
        array = target.CreateValueFromAddress(
            "array", lldb.SBAddress(address, target), array_type
        )
        reference = target.CreateValueFromData(
            "input", reference_data, array_type.GetReferenceType()
        )
        assert array.GetSummary() == '"' + contents[:size - 1].decode() + '"'
        assert reference.GetChildAtIndex(0).GetValueAsUnsigned() == contents[0]
        assert reference.GetNumChildren() == size
        assert reference.GetSummary() == array.GetSummary(), (
            reference.GetTypeName(), reference.GetSummary(), array.GetSummary()
        )
    print("Character-array reference summaries and children passed.")
