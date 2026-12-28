[
    {
        "data": {
            "fixes": [
                {
                    "edit": {
                        "changes": {
                            "file://$ROOT/test_resources/dot_call_import/test2.yr": [
                                {
                                    "newText": "use std::algorithm::iteration;\n",
                                    "range": {
                                        "end": {
                                            "character": 0,
                                            "line": 0
                                        },
                                        "start": {
                                            "character": 0,
                                            "line": 0
                                        }
                                    }
                                }
                            ]
                        }
                    },
                    "kind": "quickfix",
                    "title": "filter is declared in std::algorithm::iteration"
                },
                {
                    "edit": {
                        "changes": {
                            "file://$ROOT/test_resources/dot_call_import/test2.yr": [
                                {
                                    "newText": "use std::option;\n",
                                    "range": {
                                        "end": {
                                            "character": 0,
                                            "line": 0
                                        },
                                        "start": {
                                            "character": 0,
                                            "line": 0
                                        }
                                    }
                                }
                            ]
                        }
                    },
                    "kind": "quickfix",
                    "title": "filter is declared in std::option"
                }
            ]
        },
        "message": "when using uniform function call syntax",
        "range": {
            "end": {
                "character": 21,
                "line": 4
            },
            "start": {
                "character": 15,
                "line": 4
            }
        },
        "relatedInformation": [
            {
                "location": {
                    "range": {
                        "end": {
                            "character": 21,
                            "line": 4
                        },
                        "start": {
                            "character": 15,
                            "line": 4
                        }
                    },
                    "uri": "file://$ROOT/test_resources/dot_call_import/test2.yr"
                },
                "message": "undefined symbol filter"
            },
            {
                "location": {
                    "range": {
                        "end": {
                            "character": 7,
                            "line": 2
                        },
                        "start": {
                            "character": 3,
                            "line": 2
                        }
                    },
                    "uri": "file://$ROOT/test_resources/dot_call_import/test2.yr"
                },
                "message": "when validating test2::main"
            }
        ],
        "severity": 3,
        "source": "ymirc"
    },
    {
        "code": "E4220",
        "message": "type [i32] has no field named filter",
        "range": {
            "end": {
                "character": 21,
                "line": 4
            },
            "start": {
                "character": 15,
                "line": 4
            }
        },
        "relatedInformation": [
            {
                "location": {
                    "range": {
                        "end": {
                            "character": 7,
                            "line": 2
                        },
                        "start": {
                            "character": 3,
                            "line": 2
                        }
                    },
                    "uri": "file://$ROOT/test_resources/dot_call_import/test2.yr"
                },
                "message": "when validating test2::main"
            }
        ],
        "severity": 1,
        "source": "ymirc"
    }
]
